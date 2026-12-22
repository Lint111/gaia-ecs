#include "test_common.h"
#include "test_query_core_shared.h"

namespace {
	struct DirectTypedPositionSoA {
		GAIA_LAYOUT(SoA);
		float x, y, z;
	};

	struct ReductionVelocity {
		float x, y, z;
	};
} // namespace

TEST_CASE("Query - empty storage is copyable") {
	ecs::detail::QueryImplStorage source;
	ecs::detail::QueryImplStorage copy(source);
	ecs::detail::QueryImplStorage assigned;
	assigned = source;
}

TEST_CASE("Query - maximum term capacity is usable") {
	TestWorld twld;

	ecs::Entity terms[ecs::MAX_ITEMS_IN_QUERY]{};
	const auto entity = wld.add();
	auto query = wld.uquery();
	GAIA_FOR(ecs::MAX_ITEMS_IN_QUERY) {
		terms[i] = wld.add();
		wld.add(entity, terms[i]);
		query.all(terms[i]);
	}

	CHECK(query.count() == 1);
	expect_exact_entities(query, {entity});
}

TEST_CASE("Query Filter - maximum changed term capacity is usable") {
	TestWorld twld;

	ecs::Entity terms[ecs::MAX_ITEMS_IN_QUERY]{};
	const auto entity = wld.add();
	auto query = wld.uquery();
	GAIA_FOR(ecs::MAX_ITEMS_IN_QUERY) {
		terms[i] = wld.add();
		wld.add(entity, terms[i]);
		query.all(terms[i]);
	}
	GAIA_FOR(ecs::MAX_ITEMS_IN_QUERY) query.changed(terms[i]);

	CHECK(query.count() == 1);
	expect_exact_entities(query, {entity});
}

TEST_CASE("Query - assignment releases overwritten cached query") {
	TestWorld twld;

	const auto entity = wld.add();
	wld.add<Position>(entity, {1.0f, 2.0f, 3.0f});
	wld.add<Acceleration>(entity, {4.0f, 5.0f, 6.0f});

	CHECK(wld.test_query_cache_count() == 0);

	{
		auto retained = wld.query().all<Position>();
		CHECK(retained.count() == 1);
		CHECK(wld.test_query_cache_count() == 1);

		retained = wld.query().all<Acceleration>();
		CHECK(retained.count() == 1);
		CHECK(wld.test_query_cache_count() == 1);

		auto source = wld.query().all<Position>().all<Acceleration>();
		CHECK(source.count() == 1);
		CHECK(wld.test_query_cache_count() == 2);

		retained = source;
		CHECK(retained.count() == 1);
		CHECK(wld.test_query_cache_count() == 1);
	}

	CHECK(wld.test_query_cache_count() == 0);
}

TEST_CASE("Query - cleanup invalidates retained query state") {
	TestWorld twld;
	bool cached = true;
	bool shared = false;
	SUBCASE("Cached") {}
	SUBCASE("Shared") {
		shared = true;
	}
	SUBCASE("Uncached") {
		cached = false;
	}

	auto retained = wld.query();
	if (!cached)
		retained = wld.uquery();
	if (shared)
		retained.scope(ecs::QueryCacheScope::Shared);
	retained.all<Position>();
	const auto oldEntity = wld.add();
	wld.add<Position>(oldEntity, {1, 2, 3});
	CHECK(retained.count() == 1);
	auto beforeCleanupCopy = retained;

	wld.cleanup();
	// Reuse both query slots and component ids for unrelated state.
	const auto newEntity = wld.add();
	wld.add<Acceleration>(newEntity, {4, 5, 6});
	auto replacement = wld.query().all(ecs::Core);
	const auto replacementCount = replacement.count();
	CHECK(replacementCount > 0);
	CHECK_FALSE(retained.is_cached());
	CHECK_FALSE(beforeCleanupCopy.is_cached());

	retained.reset();
	auto afterCleanupCopy = beforeCleanupCopy;
	auto moved = GAIA_MOV(beforeCleanupCopy);
	for (auto* query: {&retained, &afterCleanupCopy, &moved}) {
		CHECK(query->count() == 0);
		CHECK(query->empty());
		uint32_t count = 0;
		query->each([&](ecs::Entity) {
			++count;
		});
		CHECK(count == 0);
		query->each([&](ecs::Iter&) {
			++count;
		});
		CHECK(count == 0);
		cnt::darray<ecs::Entity> entities;
		query->arr(entities);
		CHECK(entities.empty());
	}
	CHECK(replacement.is_cached());
	CHECK(replacement.count() == replacementCount);

	// Reauthoring starts with the new world's ids, not the previous filter.
	retained.all<Acceleration>();
	expect_exact_entities(retained, {newEntity});
	uint32_t typedCount = 0;
	retained.each([&](const Acceleration& value) {
		CHECK(value.x == 4);
		++typedCount;
	});
	CHECK(typedCount == 1);
	CHECK(retained.scope() == (shared ? ecs::QueryCacheScope::Shared : ecs::QueryCacheScope::Local));
}

TEST_CASE("Query - stale query lifetime cannot release replacement state") {
	TestWorld twld;
	auto replacement = wld.query();
	{
		auto stale = wld.query().all<Position>();
		(void)stale.count();
		wld.cleanup();
		replacement = wld.query().all(ecs::Core);
		(void)replacement.count();
		CHECK(wld.test_query_cache_count() == 1);

		SUBCASE("Destruction") {}
		SUBCASE("Explicit destroy") {
			stale.destroy();
		}
		SUBCASE("Copy and assignment") {
			auto copy = stale;
			auto assigned = wld.query();
			assigned = stale;
			stale = wld.query();
		}
	}
	CHECK(replacement.is_cached());
	CHECK(wld.test_query_cache_count() == 1);
	CHECK(replacement.count() > 0);
}

TEST_CASE("Query - cleanup invalidates pending builder commands") {
	TestWorld twld;
	for (uint32_t cycle = 0; cycle < 3; ++cycle) {
		auto pending = wld.query().all<Position>();
		auto pendingCopy = pending;
		auto uncached = wld.uquery().all<Position>();
		wld.cleanup();
		auto replacement = wld.query().all(ecs::Core);
		CHECK(pending.count() == 0);
		CHECK(pendingCopy.count() == 0);
		CHECK(uncached.count() == 0);
		CHECK(replacement.count() > 0);
		uint32_t count = 0;
		replacement.each([&](ecs::Entity entity) {
			CHECK(wld.has(entity, ecs::Core));
			++count;
		});
		CHECK(count > 0);
	}
}

TEST_CASE("Query - cleanup allows authoring with new world state") {
	TestWorld twld;
	auto query = wld.query().all<Position>().reads<Position>();
	(void)query.count();
	wld.cleanup();
	CHECK(query.id() == ecs::QueryIdBad);
	CHECK(query.gen() == ecs::QueryIdBad);
	CHECK(query.custom_reads().empty());

	const auto entity = wld.add();
	wld.add<Acceleration>(entity, {4, 5, 6});
	const auto relation = wld.add();
	wld.add(entity, ecs::Pair(relation, entity));
	int context = 0;
	query.ctx(&context).main_thread().cache_src_trav(8);
	SUBCASE("Access before terms") {
		query.reads<Acceleration>().all<Acceleration>();
		CHECK(query.custom_reads().size() == 1);
	}
	SUBCASE("Variable before terms") {
		query.var_name(ecs::Var0, "source").set_var("source", entity);
		query.all(ecs::Pair(relation, ecs::Var0)).all<Acceleration>();
		query.set_var("source", entity);
	}
	SUBCASE("Expression variables") {
		query.add("(%e,$source), Acceleration", relation.value()).set_var("source", entity);
	}
	SUBCASE("Pending builder after cleanup") {
		query.all<Acceleration&>().no_access();
		CHECK(query.access(wld.add<Acceleration>().entity) == ecs::QueryAccess::None);
	}
	expect_exact_entities(query, {entity});
	CHECK(query.ctx() == &context);
	CHECK(query.main_thread_required());
	CHECK(query.cache_src_trav() == 8);
}

TEST_CASE("Query - QueryResult") {
	SUBCASE("Cached query") {
		Test_Query_QueryResult<ecs::Query>();
	}
	SUBCASE("Non-cached query") {
		Test_Query_QueryResult<QueryUncached>();
	}
	SUBCASE("Caching") {
		struct Player {};
		struct Health {
			uint32_t value;
		};

		TestWorld twld;

		const auto player = wld.add();
		wld.build(player).add<Player>().add<Health>();

		uint32_t matches = 0;
		auto qp = wld.query().all<Health>().all<Player>();
		qp.each([&matches]() {
			++matches;
		});
		CHECK(matches == 1);

		// Add new entity with some new component. Creates a new archetype.
		const auto something = wld.add();
		wld.add<Something>(something);

		// We still need to match the player entity once
		matches = 0;
		qp.each([&matches]() {
			++matches;
		});
		CHECK(matches == 1);

		// New the new item also has the health component
		wld.add<Health>(something);

		// We still need to match the player entity once
		matches = 0;
		qp.each([&matches]() {
			++matches;
		});
		CHECK(matches == 1);
	}
}

TEST_CASE("Query - iterator local reduction updates visible rows") {
	TestWorld twld;

	const auto e0 = wld.add();
	wld.add<Position>(e0, {1.0f, 2.0f, 3.0f});
	wld.add<ReductionVelocity>(e0, {10.0f, 20.0f, 30.0f});

	const auto e1 = wld.add();
	wld.add<Position>(e1, {4.0f, 5.0f, 6.0f});
	wld.add<ReductionVelocity>(e1, {1.0f, 2.0f, 3.0f});
	wld.enable(e1, false);

	auto q = wld.query().all<Position&>().all<ReductionVelocity>();
	constexpr float dt = 0.5f;

	auto update = [&](ecs::Constraints constraints) {
		float total = 0.0f;
		q.each(
				[&](ecs::Iter& it) {
					auto p = it.view_mut<Position>(0);
					auto v = it.view<ReductionVelocity>(1);

					float localTotal = 0.0f;
					GAIA_EACH(it) {
						p[i].x += v[i].x * dt;
						p[i].y += v[i].y * dt;
						p[i].z += v[i].z * dt;
						localTotal += p[i].x + p[i].y + p[i].z;
					}
					total += localTotal;
				},
				constraints);
		return total;
	};

	CHECK(update(ecs::Constraints::EnabledOnly) == doctest::Approx(36.0f));
	const auto p0 = wld.get<Position>(e0);
	CHECK(p0.x == doctest::Approx(6.0f));
	CHECK(p0.y == doctest::Approx(12.0f));
	CHECK(p0.z == doctest::Approx(18.0f));

	const auto p1Before = wld.get<Position>(e1);
	CHECK(p1Before.x == doctest::Approx(4.0f));
	CHECK(p1Before.y == doctest::Approx(5.0f));
	CHECK(p1Before.z == doctest::Approx(6.0f));

	CHECK(update(ecs::Constraints::DisabledOnly) == doctest::Approx(18.0f));
	const auto p1 = wld.get<Position>(e1);
	CHECK(p1.x == doctest::Approx(4.5f));
	CHECK(p1.y == doctest::Approx(6.0f));
	CHECK(p1.z == doctest::Approx(7.5f));
}

TEST_CASE("Query - query plan classification") {
	using PlanMode = ecs::detail::QueryImpl::QueryPlanMode;
	using PayloadKind = ecs::detail::QueryImpl::ExecPayloadKind;
	auto expect_materialized_entities = [](auto& query, std::initializer_list<ecs::Entity> expected) {
		const bool expectedEmpty = expected.size() == 0;
		CHECK(query.empty() == expectedEmpty);
		CHECK(query.count() == expected.size());
		expect_exact_entities(query, expected);

		cnt::darr<ecs::Entity> actual;
		query.arr(actual);
		CHECK(actual.size() == expected.size());
		for (const auto exp: expected) {
			bool found = false;
			for (const auto got: actual) {
				if (got != exp)
					continue;
				found = true;
				break;
			}
			CHECK(found);
		}
	};

	TestWorld twld;
	const auto e = wld.add();
	wld.add<Position>(e, {1.0f, 2.0f, 3.0f});
	const auto eDisabled = wld.add();
	wld.add<Position>(eDisabled, {4.0f, 5.0f, 6.0f});
	wld.enable(eDisabled, false);

	auto q = wld.query().all<Position>();
	const auto directPlan = q.test_typed_plan([](const Position&) {});
	CHECK(directPlan.mode == PlanMode::DirectDense);
	CHECK(directPlan.flags == ecs::detail::QueryImpl::QueryPlanFlag_None);
	CHECK(directPlan.idxFrom < directPlan.idxTo);

	auto qMissing = wld.query().all<Scale>();
	const auto emptyTypedPlan = qMissing.test_typed_plan([](const Scale&) {});
	CHECK(emptyTypedPlan.mode == PlanMode::Empty);
	CHECK(emptyTypedPlan.idxFrom == emptyTypedPlan.idxTo);

	const auto emptyIterPlan = qMissing.test_iter_plan();
	CHECK(emptyIterPlan.mode == PlanMode::Empty);
	CHECK(emptyIterPlan.idxFrom == emptyIterPlan.idxTo);

	const auto iterPlan = q.test_iter_plan();
	CHECK(iterPlan.mode == PlanMode::DirectDense);
	CHECK(iterPlan.flags == ecs::detail::QueryImpl::QueryPlanFlag_None);
	CHECK(iterPlan.idxFrom < iterPlan.idxTo);

	const auto iterAcceptAllPlan = q.test_iter_plan(ecs::Constraints::AcceptAll);
	CHECK(iterAcceptAllPlan.mode == PlanMode::DirectDense);
	CHECK(iterAcceptAllPlan.flags == ecs::detail::QueryImpl::QueryPlanFlag_None);
	CHECK(iterAcceptAllPlan.idxFrom < iterAcceptAllPlan.idxTo);

	const auto iterDisabledPlan = q.test_iter_plan(ecs::Constraints::DisabledOnly);
	CHECK(iterDisabledPlan.mode == PlanMode::DirectDense);
	CHECK(iterDisabledPlan.flags == ecs::detail::QueryImpl::QueryPlanFlag_None);
	CHECK(iterDisabledPlan.idxFrom < iterDisabledPlan.idxTo);

	const auto animal = wld.add();
	const auto mammal = wld.add();
	const auto wolf = wld.add();
	wld.add(mammal, ecs::Pair(ecs::Is, animal));
	wld.add(wolf, ecs::Pair(ecs::Is, mammal));

	auto qEntitySeed = wld.query().is(animal);
	const auto entitySeedTypedPlan = qEntitySeed.test_typed_plan([](ecs::Entity) {});
	CHECK(entitySeedTypedPlan.mode == PlanMode::EntitySeed);
	CHECK(entitySeedTypedPlan.payloadKind == PayloadKind::Plain);
	CHECK(entitySeedTypedPlan.idxFrom == 0);
	CHECK(entitySeedTypedPlan.idxTo == 0);
	const auto entitySeedIterPlan = qEntitySeed.test_iter_plan();
	CHECK(entitySeedIterPlan.mode == PlanMode::EntitySeed);
	CHECK(entitySeedIterPlan.payloadKind == PayloadKind::Plain);
	expect_materialized_entities(qEntitySeed, {animal, mammal, wolf});

	auto qDirectDense = wld.query().is(animal, ecs::QueryTermOptions{}.direct());
	const auto directDenseTypedPlan = qDirectDense.test_typed_plan([](ecs::Entity) {});
	CHECK(directDenseTypedPlan.mode == PlanMode::DirectDense);
	const auto directDenseIterPlan = qDirectDense.test_iter_plan();
	CHECK(directDenseIterPlan.mode == PlanMode::DirectDense);
	expect_materialized_entities(qDirectDense, {mammal});

	auto qInEntitySeed = wld.query().in(animal);
	const auto inEntitySeedPlan = qInEntitySeed.test_typed_plan([](ecs::Entity) {});
	CHECK(inEntitySeedPlan.mode == PlanMode::EntitySeed);
	const auto inEntitySeedIterPlan = qInEntitySeed.test_iter_plan();
	CHECK(inEntitySeedIterPlan.mode == PlanMode::EntitySeed);
	expect_materialized_entities(qInEntitySeed, {mammal, wolf});

	uint32_t enabledRows = 0;
	q.each([&](ecs::Iter& it) {
		enabledRows += it.size();
	});
	CHECK(enabledRows == 1);

	uint32_t acceptAllRows = 0;
	q.each(
			[&](ecs::Iter& it) {
				acceptAllRows += it.size();
			},
			ecs::Constraints::AcceptAll);
	CHECK(acceptAllRows == 2);

	uint32_t disabledRows = 0;
	q.each(
			[&](ecs::Iter& it) {
				disabledRows += it.size();
			},
			ecs::Constraints::DisabledOnly);
	CHECK(disabledRows == 1);

	auto qChanged = wld.query().all<Position>().changed<Position>();
	const auto filteredPlan = qChanged.test_typed_plan([](const Position&) {});
	CHECK(filteredPlan.mode == PlanMode::DirectDense);
	CHECK((filteredPlan.flags & ecs::detail::QueryImpl::QueryPlanFlag_Filtered) != 0);
	CHECK(filteredPlan.idxFrom < filteredPlan.idxTo);

	const auto filteredIterPlan = qChanged.test_iter_plan();
	CHECK(filteredIterPlan.mode == PlanMode::DirectDense);
	CHECK((filteredIterPlan.flags & ecs::detail::QueryImpl::QueryPlanFlag_Filtered) != 0);
	CHECK(filteredIterPlan.idxFrom < filteredIterPlan.idxTo);

	{
		SparseTestWorld sparseTwld;
		const auto sparse = sparseTwld.m_w.add();
		sparseTwld.m_w.add<PositionSparse>(sparse, {10.0f, 11.0f, 12.0f});
		const auto sparseTypedPlan =
				sparseTwld.m_w.query().all<PositionSparse>().test_typed_plan([](const PositionSparse&) {});
		CHECK(sparseTypedPlan.mode == PlanMode::SparseDense);
		CHECK(sparseTypedPlan.payloadKind == PayloadKind::Plain);
		CHECK(sparseTypedPlan.idxFrom < sparseTypedPlan.idxTo);
	}
	const auto eats = wld.add();
	const auto missingGroup = wld.add();
	auto qGrouped = wld.query().all<Position>().group_by(eats).group_id(missingGroup);
	const auto emptyPlan = qGrouped.test_typed_plan([](const Position&) {});
	CHECK(emptyPlan.mode == PlanMode::Empty);
	CHECK(emptyPlan.payloadKind == PayloadKind::Grouped);
	CHECK((emptyPlan.flags & ecs::detail::QueryImpl::QueryPlanFlag_Grouped) != 0);
	CHECK(emptyPlan.idxFrom == emptyPlan.idxTo);

	const auto groupedIterPlan = qGrouped.test_iter_plan();
	CHECK(groupedIterPlan.mode == PlanMode::Empty);
	CHECK(groupedIterPlan.payloadKind == PayloadKind::Grouped);
	CHECK((groupedIterPlan.flags & ecs::detail::QueryImpl::QueryPlanFlag_Grouped) != 0);
	CHECK(groupedIterPlan.idxFrom == groupedIterPlan.idxTo);

	auto qSortedMissing = wld.query().all<Scale>().sort_by(
			wld.get<Position>(), []([[maybe_unused]] const ecs::World& world, const void* pData0, const void* pData1) {
				const auto& p0 = *static_cast<const Position*>(pData0);
				const auto& p1 = *static_cast<const Position*>(pData1);
				if (p0.x < p1.x)
					return -1;
				if (p0.x > p1.x)
					return 1;
				return 0;
			});
	const auto emptySortedTypedPlan = qSortedMissing.test_typed_plan([](const Scale&) {});
	CHECK(emptySortedTypedPlan.mode == PlanMode::Empty);
	CHECK(emptySortedTypedPlan.idxFrom == emptySortedTypedPlan.idxTo);

	const auto emptySortedIterPlan = qSortedMissing.test_iter_plan();
	CHECK(emptySortedIterPlan.mode == PlanMode::Empty);
	CHECK(emptySortedIterPlan.idxFrom == emptySortedIterPlan.idxTo);

	const auto child = wld.add();
	wld.add<Position>(child, {7.0f, 8.0f, 9.0f});
	wld.add(child, ecs::Pair(ecs::ChildOf, e));
	auto qDepthOrder = wld.query().all<Position>().depth_order(ecs::ChildOf);
	const auto depthTypedPlan = qDepthOrder.test_typed_plan([](const Position&) {});
	CHECK(depthTypedPlan.mode == PlanMode::DirectDense);
	CHECK(depthTypedPlan.payloadKind == PayloadKind::Grouped);
	CHECK((depthTypedPlan.flags & ecs::detail::QueryImpl::QueryPlanFlag_Grouped) != 0);
	CHECK((depthTypedPlan.flags & ecs::detail::QueryImpl::QueryPlanFlag_Sorted) != 0);
	CHECK((depthTypedPlan.flags & ecs::detail::QueryImpl::QueryPlanFlag_BarrierCache) == 0);
	CHECK(depthTypedPlan.idxFrom < depthTypedPlan.idxTo);

	const auto depthIterPlan = qDepthOrder.test_iter_plan();
	CHECK(depthIterPlan.mode == PlanMode::DirectDense);
	CHECK(depthIterPlan.payloadKind == PayloadKind::Grouped);
	CHECK((depthIterPlan.flags & ecs::detail::QueryImpl::QueryPlanFlag_Sorted) != 0);
	CHECK((depthIterPlan.flags & ecs::detail::QueryImpl::QueryPlanFlag_BarrierCache) == 0);
	CHECK(depthIterPlan.idxFrom < depthIterPlan.idxTo);

	const auto depthAcceptAllPlan = qDepthOrder.test_iter_plan(ecs::Constraints::AcceptAll);
	CHECK(depthAcceptAllPlan.mode == PlanMode::DirectDense);
	CHECK(depthAcceptAllPlan.payloadKind == PayloadKind::Grouped);
	CHECK((depthAcceptAllPlan.flags & ecs::detail::QueryImpl::QueryPlanFlag_Grouped) != 0);
	CHECK((depthAcceptAllPlan.flags & ecs::detail::QueryImpl::QueryPlanFlag_Sorted) != 0);
	CHECK((depthAcceptAllPlan.flags & ecs::detail::QueryImpl::QueryPlanFlag_BarrierCache) == 0);
	CHECK(depthAcceptAllPlan.idxFrom < depthAcceptAllPlan.idxTo);

	const auto depthDisabledOnlyPlan = qDepthOrder.test_iter_plan(ecs::Constraints::DisabledOnly);
	CHECK(depthDisabledOnlyPlan.mode == PlanMode::DirectDense);
	CHECK(depthDisabledOnlyPlan.payloadKind == PayloadKind::Grouped);
	CHECK((depthDisabledOnlyPlan.flags & ecs::detail::QueryImpl::QueryPlanFlag_Grouped) != 0);
	CHECK((depthDisabledOnlyPlan.flags & ecs::detail::QueryImpl::QueryPlanFlag_Sorted) != 0);
	CHECK((depthDisabledOnlyPlan.flags & ecs::detail::QueryImpl::QueryPlanFlag_BarrierCache) == 0);
	CHECK(depthDisabledOnlyPlan.idxFrom < depthDisabledOnlyPlan.idxTo);

	wld.enable(e, false);
	const auto depthTypedPrunedPlan = qDepthOrder.test_typed_plan([](const Position&) {});
	CHECK(depthTypedPrunedPlan.mode == PlanMode::Traversal);
	CHECK(depthTypedPrunedPlan.payloadKind == PayloadKind::NonTrivial);
	CHECK((depthTypedPrunedPlan.flags & ecs::detail::QueryImpl::QueryPlanFlag_Grouped) != 0);
	CHECK((depthTypedPrunedPlan.flags & ecs::detail::QueryImpl::QueryPlanFlag_Sorted) != 0);
	CHECK((depthTypedPrunedPlan.flags & ecs::detail::QueryImpl::QueryPlanFlag_BarrierCache) != 0);
	CHECK(depthTypedPrunedPlan.idxFrom < depthTypedPrunedPlan.idxTo);

	const auto depthEnabledPrunedPlan = qDepthOrder.test_iter_plan();
	CHECK(depthEnabledPrunedPlan.mode == PlanMode::Traversal);
	CHECK(depthEnabledPrunedPlan.payloadKind == PayloadKind::NonTrivial);
	CHECK((depthEnabledPrunedPlan.flags & ecs::detail::QueryImpl::QueryPlanFlag_Grouped) != 0);
	CHECK((depthEnabledPrunedPlan.flags & ecs::detail::QueryImpl::QueryPlanFlag_Sorted) != 0);
	CHECK((depthEnabledPrunedPlan.flags & ecs::detail::QueryImpl::QueryPlanFlag_BarrierCache) != 0);
	CHECK(depthEnabledPrunedPlan.idxFrom < depthEnabledPrunedPlan.idxTo);

	const auto depthDisabledPrunedPlan = qDepthOrder.test_iter_plan(ecs::Constraints::DisabledOnly);
	CHECK(depthDisabledPrunedPlan.mode == PlanMode::Traversal);
	CHECK(depthDisabledPrunedPlan.payloadKind == PayloadKind::NonTrivial);
	CHECK((depthDisabledPrunedPlan.flags & ecs::detail::QueryImpl::QueryPlanFlag_Grouped) != 0);
	CHECK((depthDisabledPrunedPlan.flags & ecs::detail::QueryImpl::QueryPlanFlag_Sorted) != 0);
	CHECK((depthDisabledPrunedPlan.flags & ecs::detail::QueryImpl::QueryPlanFlag_BarrierCache) != 0);
	CHECK(depthDisabledPrunedPlan.idxFrom < depthDisabledPrunedPlan.idxTo);
}

TEST_CASE("Query - direct typed chunk rows") {
	constexpr uint32_t N = 1'800;
	constexpr uint32_t Disabled = 17;

	SUBCASE("AoS") {
		TestWorld twld;
		cnt::darr<ecs::Entity> ents;
		ents.reserve(N);

		GAIA_FOR(N) {
			const auto f = (float)i;
			const auto e = wld.add();
			ents.push_back(e);
			wld.add<Position>(e, {f, f * 2.0f, f * 3.0f});
		}

		GAIA_FOR(Disabled)
		wld.enable(ents[i], false);

		auto q = wld.query().all<Position&>();
		CHECK(q.count() == N - Disabled);

		uint32_t cnt = 0;
		q.each([&](Position& p) {
			p.x += 1.0f;
			p.y += 2.0f;
			p.z += 3.0f;
			++cnt;
		});
		CHECK(cnt == N - Disabled);

		cnt = 0;
		auto qRead = wld.query().all<Position>();
		qRead.each([&](const Position& p) {
			CHECK(p.x == p.y * 0.5f);
			CHECK(p.z == p.y * 1.5f);
			++cnt;
		});
		CHECK(cnt == N - Disabled);
	}

	SUBCASE("SoA") {
		TestWorld twld;
		cnt::darr<ecs::Entity> ents;
		ents.reserve(N);

		GAIA_FOR(N) {
			const auto f = (float)i;
			const auto e = wld.add();
			ents.push_back(e);
			wld.add<DirectTypedPositionSoA>(e, {f, f * 2.0f, f * 3.0f});
		}

		GAIA_FOR(Disabled)
		wld.enable(ents[i], false);

		auto q = wld.query().all<DirectTypedPositionSoA>();
		CHECK(q.count() == N - Disabled);

		uint32_t cnt = 0;
		float sumX = 0.0f;
		q.each([&](const DirectTypedPositionSoA& p) {
			CHECK(p.x >= (float)Disabled);
			CHECK(p.x == p.y * 0.5f);
			CHECK(p.z == p.y * 1.5f);
			sumX += p.x;
			++cnt;
		});
		float expectedSumX = 0.0f;
		for (uint32_t i = Disabled; i < N; ++i)
			expectedSumX += (float)i;
		CHECK(sumX == expectedSumX);
		CHECK(cnt == N - Disabled);
	}
}

template <typename TQuery>
void Test_Query_SourceLookup() {
	constexpr bool UseCachedQuery = use_cached_query_v<TQuery>;

	TestWorld twld;

	struct Level {
		uint32_t value;
	};
	struct Mode {};

	constexpr uint32_t N = 64;
	cnt::darr<ecs::Entity> positionEntities;
	positionEntities.reserve(N);
	GAIA_FOR(N) {
		auto e = wld.add();
		wld.add<Position>(e, {(float)i, (float)i, (float)i});
		positionEntities.push_back(e);
	}
	auto expect_positions = [&](auto& query, bool expectMatch) {
		cnt::darr<ecs::Entity> actual;
		query.each([&](ecs::Entity entity) {
			actual.push_back(entity);
		});

		if (!expectMatch) {
			CHECK(actual.empty());
			return;
		}

		CHECK(actual.size() == positionEntities.size());
		for (const auto exp: positionEntities) {
			bool found = false;
			for (const auto got: actual) {
				if (got != exp)
					continue;
				found = true;
				break;
			}
			CHECK(found);
		}
	};
	auto expect_entity_materialization = [&](auto& query, uint32_t expectedCount) {
		CHECK(query.empty() == (expectedCount == 0));
		CHECK(query.count() == expectedCount);

		uint32_t eachCount = 0;
		query.each([&](ecs::Entity) {
			++eachCount;
		});
		CHECK(eachCount == expectedCount);

		cnt::darr<ecs::Entity> actual;
		query.arr(actual);
		CHECK(actual.size() == expectedCount);
	};

	(void)wld.add<Level>();
	const auto game = wld.add();

	(void)wld.add<Level>(game, {1});
	auto qSrc = make_query<UseCachedQuery>(wld) //
									.template all<Position>()
									.template all<Level>(ecs::QueryTermOptions{}.src(game));
	CHECK(qSrc.count() == N);
	expect_positions(qSrc, true);

	auto qSrcOnly = make_query<UseCachedQuery>(wld).template all<Level>(ecs::QueryTermOptions{}.src(game));
	const auto srcOnlyBytecode = qSrcOnly.bytecode();
	CHECK(srcOnlyBytecode.find("src_all: 1") != BadIndex);
	CHECK(srcOnlyBytecode.find("ids_all:") == BadIndex);
	const auto srcOnlyInitialCount = qSrcOnly.count();
	CHECK(srcOnlyInitialCount > N);
	expect_entity_materialization(qSrcOnly, srcOnlyInitialCount);
	const auto srcOnlyOpSignature = qSrcOnly.fetch().op_signature();
	const auto srcOnlyOpCount = qSrcOnly.fetch().op_count();
	auto expect_src_only_shape_stable = [&]() {
		CHECK(qSrcOnly.bytecode() == srcOnlyBytecode);
		CHECK(qSrcOnly.fetch().op_signature() == srcOnlyOpSignature);
		CHECK(qSrcOnly.fetch().op_count() == srcOnlyOpCount);
	};

	auto qSrcOnlyOr = make_query<UseCachedQuery>(wld)
												.template or_<Level>(ecs::QueryTermOptions{}.src(game))
												.template or_<Mode>(ecs::QueryTermOptions{}.src(game));
	const auto srcOnlyOrBytecode = qSrcOnlyOr.bytecode();
	CHECK(srcOnlyOrBytecode.find("src_or: 2") != BadIndex);
	CHECK(srcOnlyOrBytecode.find("ids_all:") == BadIndex);
	CHECK(srcOnlyOrBytecode.find("ids_or:") == BadIndex);
	const auto srcOnlyOrInitialCount = qSrcOnlyOr.count();
	CHECK(srcOnlyOrInitialCount == qSrcOnly.count());
	expect_entity_materialization(qSrcOnlyOr, srcOnlyOrInitialCount);
	const auto srcOnlyOrOpSignature = qSrcOnlyOr.fetch().op_signature();
	const auto srcOnlyOrOpCount = qSrcOnlyOr.fetch().op_count();
	auto expect_src_only_or_shape_stable = [&]() {
		CHECK(qSrcOnlyOr.bytecode() == srcOnlyOrBytecode);
		CHECK(qSrcOnlyOr.fetch().op_signature() == srcOnlyOrOpSignature);
		CHECK(qSrcOnlyOr.fetch().op_count() == srcOnlyOrOpCount);
	};

	auto qSrcOnlyNot = make_query<UseCachedQuery>(wld).template no<Mode>(ecs::QueryTermOptions{}.src(game));
	const auto srcOnlyNotBytecode = qSrcOnlyNot.bytecode();
	CHECK(srcOnlyNotBytecode.find("src_not: 1") != BadIndex);
	CHECK(srcOnlyNotBytecode.find("ids_all:") == BadIndex);
	const auto srcOnlyNotInitialCount = qSrcOnlyNot.count();
	CHECK(srcOnlyNotInitialCount == qSrcOnly.count());
	expect_entity_materialization(qSrcOnlyNot, srcOnlyNotInitialCount);
	const auto srcOnlyNotOpSignature = qSrcOnlyNot.fetch().op_signature();
	const auto srcOnlyNotOpCount = qSrcOnlyNot.fetch().op_count();
	auto expect_src_only_not_shape_stable = [&]() {
		CHECK(qSrcOnlyNot.bytecode() == srcOnlyNotBytecode);
		CHECK(qSrcOnlyNot.fetch().op_signature() == srcOnlyNotOpSignature);
		CHECK(qSrcOnlyNot.fetch().op_count() == srcOnlyNotOpCount);
	};

	wld.add<Mode>(game);
	CHECK(qSrcOnly.count() > N);
	expect_src_only_shape_stable();
	CHECK(qSrcOnlyOr.count() == qSrcOnly.count());
	expect_src_only_or_shape_stable();
	CHECK(qSrcOnlyNot.count() == 0);
	expect_entity_materialization(qSrcOnlyNot, 0);
	expect_src_only_not_shape_stable();
	wld.del<Mode>(game);
	CHECK(qSrcOnlyNot.count() == qSrcOnly.count());
	expect_src_only_shape_stable();
	expect_src_only_or_shape_stable();
	expect_src_only_not_shape_stable();

	wld.del<Level>(game);
	CHECK(qSrc.count() == 0);
	expect_positions(qSrc, false);
	CHECK(qSrcOnly.count() == 0);
	expect_entity_materialization(qSrcOnly, 0);
	expect_src_only_shape_stable();
	CHECK(qSrcOnlyOr.count() == 0);
	expect_entity_materialization(qSrcOnlyOr, 0);
	expect_src_only_or_shape_stable();
	const auto srcOnlyNotWithoutLevelCount = qSrcOnlyNot.count();
	CHECK(srcOnlyNotWithoutLevelCount > N);
	expect_entity_materialization(qSrcOnlyNot, srcOnlyNotWithoutLevelCount);
	expect_src_only_not_shape_stable();

	wld.add<Level>(game, {2});
	CHECK(qSrc.count() == N);
	expect_positions(qSrc, true);
	CHECK(qSrcOnly.count() > N);
	expect_src_only_shape_stable();
	CHECK(qSrcOnlyOr.count() == qSrcOnly.count());
	expect_src_only_or_shape_stable();
	expect_src_only_not_shape_stable();

	const auto root = wld.add();
	const auto parent = wld.add();
	const auto scene = wld.add();
	wld.child(scene, parent);
	wld.child(parent, root);

	auto qSourceTravOnly = make_query<UseCachedQuery>(wld).template all<Level>(ecs::QueryTermOptions{}.src(scene).trav());
	const auto sourceTravOnlyBytecode = qSourceTravOnly.bytecode();
	CHECK(sourceTravOnlyBytecode.find("src_all: 1") != BadIndex);
	CHECK(sourceTravOnlyBytecode.find("ids_all:") == BadIndex);
	CHECK(qSourceTravOnly.count() == 0);
	expect_entity_materialization(qSourceTravOnly, 0);
	const auto sourceTravOnlyOpSignature = qSourceTravOnly.fetch().op_signature();
	const auto sourceTravOnlyOpCount = qSourceTravOnly.fetch().op_count();
	auto expect_source_trav_only_shape_stable = [&]() {
		CHECK(qSourceTravOnly.bytecode() == sourceTravOnlyBytecode);
		CHECK(qSourceTravOnly.fetch().op_signature() == sourceTravOnlyOpSignature);
		CHECK(qSourceTravOnly.fetch().op_count() == sourceTravOnlyOpCount);
	};

	auto qSelfUp = make_query<UseCachedQuery>(wld) //
										 .template all<Position>()
										 .template all<Level>(ecs::QueryTermOptions{}.src(scene).trav());
	auto qUpOnly = make_query<UseCachedQuery>(wld) //
										 .template all<Position>()
										 .template all<Level>(ecs::QueryTermOptions{}.src(scene).trav_up());
	auto qUpDepth0 = make_query<UseCachedQuery>(wld) //
											 .template all<Position>()
											 .template all<Level>(ecs::QueryTermOptions{}.src(scene).trav_up().trav_depth(0));
	auto qParentOnly = make_query<UseCachedQuery>(wld) //
												 .template all<Position>()
												 .template all<Level>(ecs::QueryTermOptions{}.src(scene).trav_parent());
	auto qSelfParent = make_query<UseCachedQuery>(wld) //
												 .template all<Position>()
												 .template all<Level>(ecs::QueryTermOptions{}.src(scene).trav_self_parent());
	auto qSelfDepth1 = make_query<UseCachedQuery>(wld) //
												 .template all<Position>()
												 .template all<Level>(ecs::QueryTermOptions{}.src(scene).trav().trav_depth(1));
	auto qDownOnly = make_query<UseCachedQuery>(wld) //
											 .template all<Position>()
											 .template all<Level>(ecs::QueryTermOptions{}.src(root).trav_down());
	auto qDownDepth0 = make_query<UseCachedQuery>(wld) //
												 .template all<Position>()
												 .template all<Level>(ecs::QueryTermOptions{}.src(root).trav_down().trav_depth(0));
	auto qSelfDown = make_query<UseCachedQuery>(wld) //
											 .template all<Position>()
											 .template all<Level>(ecs::QueryTermOptions{}.src(root).trav_self_down());
	auto qChildOnly = make_query<UseCachedQuery>(wld) //
												.template all<Position>()
												.template all<Level>(ecs::QueryTermOptions{}.src(root).trav_child());
	auto qSelfChild = make_query<UseCachedQuery>(wld) //
												.template all<Position>()
												.template all<Level>(ecs::QueryTermOptions{}.src(root).trav_self_child());
	auto qSelfDownDepth1 = make_query<UseCachedQuery>(wld) //
														 .template all<Position>()
														 .template all<Level>(ecs::QueryTermOptions{}.src(root).trav_self_down().trav_depth(1));

	CHECK(qSourceTravOnly.count() == 0);
	expect_source_trav_only_shape_stable();
	CHECK(qSelfUp.count() == 0);
	expect_positions(qSelfUp, false);
	CHECK(qUpOnly.count() == 0);
	expect_positions(qUpOnly, false);
	CHECK(qUpDepth0.count() == qUpOnly.count());
	CHECK(qParentOnly.count() == 0);
	expect_positions(qParentOnly, false);
	CHECK(qSelfParent.count() == 0);
	expect_positions(qSelfParent, false);
	CHECK(qSelfDepth1.count() == 0);
	expect_positions(qSelfDepth1, false);
	CHECK(qDownOnly.count() == 0);
	expect_positions(qDownOnly, false);
	CHECK(qDownDepth0.count() == qDownOnly.count());
	CHECK(qSelfDown.count() == 0);
	expect_positions(qSelfDown, false);
	CHECK(qChildOnly.count() == 0);
	expect_positions(qChildOnly, false);
	CHECK(qSelfChild.count() == 0);
	expect_positions(qSelfChild, false);
	CHECK(qSelfDownDepth1.count() == 0);
	expect_positions(qSelfDownDepth1, false);

	wld.add<Level>(scene, {3});
	const auto sourceTravOnlySceneCount = qSourceTravOnly.count();
	CHECK(sourceTravOnlySceneCount > N);
	expect_entity_materialization(qSourceTravOnly, sourceTravOnlySceneCount);
	expect_source_trav_only_shape_stable();
	CHECK(qSelfUp.count() == N);
	expect_positions(qSelfUp, true);
	CHECK(qUpOnly.count() == 0);
	expect_positions(qUpOnly, false);
	CHECK(qUpDepth0.count() == qUpOnly.count());
	CHECK(qParentOnly.count() == 0);
	expect_positions(qParentOnly, false);
	CHECK(qSelfParent.count() == N);
	expect_positions(qSelfParent, true);
	CHECK(qSelfDepth1.count() == N);
	expect_positions(qSelfDepth1, true);
	CHECK(qDownOnly.count() == N);
	expect_positions(qDownOnly, true);
	CHECK(qDownDepth0.count() == qDownOnly.count());
	CHECK(qSelfDown.count() == N);
	expect_positions(qSelfDown, true);
	CHECK(qChildOnly.count() == 0);
	expect_positions(qChildOnly, false);
	CHECK(qSelfChild.count() == 0);
	expect_positions(qSelfChild, false);
	CHECK(qSelfDownDepth1.count() == 0);
	expect_positions(qSelfDownDepth1, false);

	wld.del<Level>(scene);
	wld.add<Level>(parent, {4});
	CHECK(qSourceTravOnly.count() > N);
	expect_source_trav_only_shape_stable();
	CHECK(qSelfUp.count() == N);
	expect_positions(qSelfUp, true);
	CHECK(qUpOnly.count() == N);
	expect_positions(qUpOnly, true);
	CHECK(qUpDepth0.count() == qUpOnly.count());
	CHECK(qParentOnly.count() == N);
	expect_positions(qParentOnly, true);
	CHECK(qSelfParent.count() == N);
	expect_positions(qSelfParent, true);
	CHECK(qSelfDepth1.count() == N);
	expect_positions(qSelfDepth1, true);
	CHECK(qDownOnly.count() == N);
	expect_positions(qDownOnly, true);
	CHECK(qDownDepth0.count() == qDownOnly.count());
	CHECK(qSelfDown.count() == N);
	expect_positions(qSelfDown, true);
	CHECK(qChildOnly.count() == N);
	expect_positions(qChildOnly, true);
	CHECK(qSelfChild.count() == N);
	expect_positions(qSelfChild, true);
	CHECK(qSelfDownDepth1.count() == N);
	expect_positions(qSelfDownDepth1, true);

	wld.del<Level>(parent);
	wld.add<Level>(root, {5});
	CHECK(qSourceTravOnly.count() > N);
	expect_source_trav_only_shape_stable();
	CHECK(qSelfUp.count() == N);
	expect_positions(qSelfUp, true);
	CHECK(qUpOnly.count() == N);
	expect_positions(qUpOnly, true);
	CHECK(qUpDepth0.count() == qUpOnly.count());
	CHECK(qParentOnly.count() == 0);
	expect_positions(qParentOnly, false);
	CHECK(qSelfParent.count() == 0);
	expect_positions(qSelfParent, false);
	CHECK(qSelfDepth1.count() == 0);
	expect_positions(qSelfDepth1, false);
	CHECK(qDownOnly.count() == 0);
	expect_positions(qDownOnly, false);
	CHECK(qDownDepth0.count() == qDownOnly.count());
	CHECK(qSelfDown.count() == N);
	expect_positions(qSelfDown, true);
	CHECK(qChildOnly.count() == 0);
	expect_positions(qChildOnly, false);
	CHECK(qSelfChild.count() == N);
	expect_positions(qSelfChild, true);
	CHECK(qSelfDownDepth1.count() == N);
	expect_positions(qSelfDownDepth1, true);
}

TEST_CASE("Query - source lookup") {
	SUBCASE("Cached query") {
		Test_Query_SourceLookup<ecs::Query>();
	}
	SUBCASE("Non-cached query") {
		Test_Query_SourceLookup<QueryUncached>();
	}
}

TEST_CASE("Query - dynamic direct source cache reuses warm matches") {
	struct DynamicSourceLevel {};
	struct DynamicSourcePosition {};
	struct DynamicSourceOther {};

	TestWorld twld;
	const auto source = wld.add();
	wld.add<DynamicSourceLevel>(source);

	constexpr uint32_t N = 8;
	GAIA_FOR(N) {
		const auto entity = wld.add();
		wld.add<DynamicSourcePosition>(entity);
	}

	auto q = wld.query() //
							 .all<DynamicSourcePosition>()
							 .all<DynamicSourceLevel>(ecs::QueryTermOptions{}.src(source));
	auto& info = q.fetch();

	CHECK(q.count() == N);
	const auto firstMatchPassCount = info.test_match_pass_count();
	CHECK(firstMatchPassCount == 1);

	CHECK(q.count() == N);
	CHECK(info.test_match_pass_count() == firstMatchPassCount);

	const auto unusedVarSource = wld.add();
	q.set_var(ecs::Var0, unusedVarSource);
	CHECK(q.count() == N);
	CHECK(info.test_match_pass_count() == firstMatchPassCount);

	wld.del<DynamicSourceLevel>(source);
	CHECK(q.count() == 0);
	const auto sourceRemovedMatchPassCount = info.test_match_pass_count();
	CHECK(sourceRemovedMatchPassCount == firstMatchPassCount + 1);

	CHECK(q.count() == 0);
	CHECK(info.test_match_pass_count() == sourceRemovedMatchPassCount);

	wld.add<DynamicSourceLevel>(source);
	CHECK(q.count() == N);
	const auto sourceRestoredMatchPassCount = info.test_match_pass_count();
	CHECK(sourceRestoredMatchPassCount == sourceRemovedMatchPassCount + 1);

	const auto sourceRestoredResultRev = info.result_cache_rev();
	wld.add<DynamicSourceOther>(source);
	CHECK(q.count() == N);
	const auto sourceMovedMatchPassCount = info.test_match_pass_count();
	CHECK(sourceMovedMatchPassCount == sourceRestoredMatchPassCount + 1);
	CHECK(info.result_cache_rev() == sourceRestoredResultRev);

	const auto unrelated = wld.add();
	wld.add<DynamicSourceOther>(unrelated);
	CHECK(q.count() == N);
	CHECK(info.test_match_pass_count() == sourceMovedMatchPassCount + 1);
}

TEST_CASE("Query - dynamic cache kind classification") {
	using DynamicKind = ecs::QueryInfo::TestDynamicCacheKind;

	struct DynamicKindPosition {};
	struct DynamicKindLevel {};
	struct DynamicKindLinkedTo {};

	TestWorld twld;
	const auto rel = wld.add<DynamicKindLinkedTo>().entity;
	const auto source = wld.add();
	const auto target = wld.add();
	const auto entity = wld.add();
	wld.add<DynamicKindLevel>(source);
	wld.add<DynamicKindLevel>(target);
	wld.add<DynamicKindPosition>(entity);
	wld.add(entity, ecs::Pair(rel, target));

	{
		ecs::QueryCtx::Data data;
		data.cachePolicy = ecs::QueryCtx::CachePolicy::Dynamic;
		data.deps.set_dep_flag(ecs::QueryCtx::DependencyHasVariableTerms);
		data.dynamicCacheKind = data.calc_dynamic_cache_kind();
		data.canReuseDynamicCache = data.calc_can_reuse_dynamic_cache();
		CHECK(data.dynamicCacheKind == DynamicKind::Variable);
		CHECK(data.canReuseDynamicCache);
		CHECK_FALSE(data.uses_direct_src_version_tracking());
		CHECK_FALSE(data.uses_src_trav_snapshot());

		data.deps.clear();
		data.deps.add_rel(rel);
		data.dynamicCacheKind = data.calc_dynamic_cache_kind();
		data.canReuseDynamicCache = data.calc_can_reuse_dynamic_cache();
		CHECK(data.dynamicCacheKind == DynamicKind::RelationOnly);
		CHECK(data.canReuseDynamicCache);
		CHECK_FALSE(data.uses_direct_src_version_tracking());
		CHECK_FALSE(data.uses_src_trav_snapshot());
	}

	auto qStatic = wld.query().all<DynamicKindPosition>();
	CHECK(qStatic.fetch().test_dynamic_cache_kind() == DynamicKind::None);
	CHECK_FALSE(qStatic.fetch().test_uses_direct_src_version_tracking());
	CHECK_FALSE(qStatic.fetch().test_uses_src_trav_snapshot());

	auto qDirectSource = wld.query() //
													 .all<DynamicKindPosition>()
													 .all<DynamicKindLevel>(ecs::QueryTermOptions{}.src(source));
	CHECK(qDirectSource.count() == 1);
	CHECK(qDirectSource.fetch().test_dynamic_cache_kind() == DynamicKind::DirectSource);
	CHECK(qDirectSource.fetch().test_uses_direct_src_version_tracking());
	CHECK_FALSE(qDirectSource.fetch().test_uses_src_trav_snapshot());

	auto qTraversedSource = wld.query() //
															.cache_src_trav(ecs::MaxCacheSrcTrav)
															.all<DynamicKindPosition>()
															.all<DynamicKindLevel>(ecs::QueryTermOptions{}.src(source).trav(rel));
	CHECK(qTraversedSource.count() == 1);
	CHECK(qTraversedSource.fetch().test_dynamic_cache_kind() == DynamicKind::TraversedSource);
	CHECK_FALSE(qTraversedSource.fetch().test_uses_direct_src_version_tracking());
	CHECK(qTraversedSource.fetch().test_uses_src_trav_snapshot());

	auto qVariableSource = wld.query().all<DynamicKindPosition>(ecs::QueryTermOptions{}.src(ecs::Var0));
	qVariableSource.set_var(ecs::Var0, entity);
	CHECK(qVariableSource.count() > 0);
	CHECK(qVariableSource.fetch().test_dynamic_cache_kind() == DynamicKind::Mixed);
	CHECK_FALSE(qVariableSource.fetch().test_uses_direct_src_version_tracking());
	CHECK_FALSE(qVariableSource.fetch().test_uses_src_trav_snapshot());

	auto qRelationVariable = wld.query().all<DynamicKindPosition>().all(ecs::Pair(rel, ecs::Var0));
	qRelationVariable.set_var(ecs::Var0, target);
	CHECK(qRelationVariable.count() == 1);
	CHECK(qRelationVariable.fetch().test_dynamic_cache_kind() == DynamicKind::Mixed);
	CHECK_FALSE(qRelationVariable.fetch().test_uses_direct_src_version_tracking());
	CHECK_FALSE(qRelationVariable.fetch().test_uses_src_trav_snapshot());
}

TEST_CASE("Query - mixed dynamic direct source cache tracks source versions") {
	using DynamicKind = ecs::QueryInfo::TestDynamicCacheKind;

	struct MixedDynamicPosition {};
	struct MixedDynamicLevel {};
	struct MixedDynamicLinkedTo {};
	struct MixedDynamicOther {};

	TestWorld twld;
	const auto rel = wld.add<MixedDynamicLinkedTo>().entity;
	const auto source = wld.add();
	const auto target = wld.add();
	const auto entity = wld.add();
	const auto existingSourceArchetype = wld.add();
	wld.add<MixedDynamicLevel>(source);
	wld.add<MixedDynamicLevel>(existingSourceArchetype);
	wld.add<MixedDynamicOther>(existingSourceArchetype);
	wld.add<MixedDynamicPosition>(entity);
	wld.add(entity, ecs::Pair(rel, target));

	auto q = wld.query() //
							 .all<MixedDynamicPosition>()
							 .all<MixedDynamicLevel>(ecs::QueryTermOptions{}.src(source))
							 .all(ecs::Pair(rel, ecs::Var0));
	q.set_var(ecs::Var0, target);
	auto& info = q.fetch();

	CHECK(q.count() == 1);
	CHECK(info.test_dynamic_cache_kind() == DynamicKind::Mixed);
	const auto warmMatchPassCount = info.test_match_pass_count();

	CHECK(q.count() == 1);
	CHECK(info.test_match_pass_count() == warmMatchPassCount);

	wld.add<MixedDynamicOther>(source);
	CHECK(q.count() == 1);
	CHECK(info.test_match_pass_count() == warmMatchPassCount + 1);
}

TEST_CASE("Query - mixed dynamic traversal cache tracks source closure") {
	using DynamicKind = ecs::QueryInfo::TestDynamicCacheKind;

	struct MixedTraversalPosition {};
	struct MixedTraversalLevel {};
	struct MixedTraversalLinkedTo {};
	struct MixedTraversalTaggedBy {};

	TestWorld twld;
	const auto rel = wld.add<MixedTraversalLinkedTo>().entity;
	const auto tagRel = wld.add<MixedTraversalTaggedBy>().entity;
	const auto rootA = wld.add();
	const auto rootB = wld.add();
	const auto rootEmpty = wld.add();
	const auto source = wld.add();
	const auto tag = wld.add();
	wld.add<MixedTraversalLevel>(rootA);
	wld.add<MixedTraversalLevel>(rootB);
	wld.add(source, ecs::Pair(rel, rootA));

	constexpr uint32_t N = 8;
	GAIA_FOR(N) {
		const auto entity = wld.add();
		wld.add<MixedTraversalPosition>(entity);
		wld.add(entity, ecs::Pair(tagRel, tag));
	}

	auto q = wld.query() //
							 .cache_src_trav(ecs::MaxCacheSrcTrav)
							 .all<MixedTraversalPosition>()
							 .all<MixedTraversalLevel>(ecs::QueryTermOptions{}.src(source).trav(rel))
							 .all(ecs::Pair(tagRel, ecs::Var0));
	q.set_var(ecs::Var0, tag);
	auto& info = q.fetch();

	CHECK(q.count() == N);
	CHECK(info.test_dynamic_cache_kind() == DynamicKind::Mixed);
	const auto firstRevision = info.result_cache_rev();
	const auto firstMatchPassCount = info.test_match_pass_count();
	CHECK(firstMatchPassCount == 1);

	CHECK(q.count() == N);
	CHECK(info.test_match_pass_count() == firstMatchPassCount);

	wld.del(source, ecs::Pair(rel, rootA));
	wld.add(source, ecs::Pair(rel, rootB));
	CHECK(q.count() == N);
	CHECK(info.test_match_pass_count() == firstMatchPassCount + 1);
	CHECK(info.result_cache_rev() == firstRevision);

	wld.del(source, ecs::Pair(rel, rootB));
	wld.add(source, ecs::Pair(rel, rootEmpty));
	CHECK(q.count() == 0);
	CHECK(info.test_match_pass_count() == firstMatchPassCount + 2);
	CHECK(info.result_cache_rev() != firstRevision);
}

TEST_CASE("Query - dynamic traversal refresh preserves reverse index revision for same membership") {
	struct DynamicTraversalPosition {};
	struct DynamicTraversalLevel {};
	struct DynamicTraversalLinkedTo {};

	TestWorld twld;
	const auto rel = wld.add<DynamicTraversalLinkedTo>().entity;
	const auto rootA = wld.add();
	const auto rootB = wld.add();
	const auto rootEmpty = wld.add();
	const auto source = wld.add();
	wld.add<DynamicTraversalLevel>(rootA);
	wld.add<DynamicTraversalLevel>(rootB);
	wld.add(source, ecs::Pair(rel, rootA));

	constexpr uint32_t N = 8;
	GAIA_FOR(N) {
		const auto entity = wld.add();
		wld.add<DynamicTraversalPosition>(entity);
	}

	auto q = wld.query() //
							 .cache_src_trav(ecs::MaxCacheSrcTrav)
							 .all<DynamicTraversalPosition>()
							 .all<DynamicTraversalLevel>(ecs::QueryTermOptions{}.src(source).trav(rel));
	auto& info = q.fetch();

	CHECK(q.count() == N);
	CHECK(info.test_uses_src_trav_snapshot());
	const auto firstRevision = info.result_cache_rev();
	const auto firstMatchPassCount = info.test_match_pass_count();
	CHECK(firstMatchPassCount == 1);

	wld.del(source, ecs::Pair(rel, rootA));
	wld.add(source, ecs::Pair(rel, rootB));
	CHECK(q.count() == N);
	CHECK(info.test_match_pass_count() == firstMatchPassCount + 1);
	CHECK(info.result_cache_rev() == firstRevision);

	wld.del(source, ecs::Pair(rel, rootB));
	wld.add(source, ecs::Pair(rel, rootEmpty));
	CHECK(q.count() == 0);
	CHECK(info.test_match_pass_count() == firstMatchPassCount + 2);
	CHECK(info.result_cache_rev() != firstRevision);
}
