#include "test_common.h"
#include "test_query_core_shared.h"

namespace {

	//! Components used to test canonical query sorting across 9-12 terms.
	struct QuerySortMaskComp0 {
		uint32_t value = 0;
	};
	struct QuerySortMaskComp1 {
		uint32_t value = 0;
	};
	struct QuerySortMaskComp2 {
		uint32_t value = 0;
	};
	struct QuerySortMaskComp3 {
		uint32_t value = 0;
	};
	struct QuerySortMaskComp4 {
		uint32_t value = 0;
	};
	struct QuerySortMaskComp5 {
		uint32_t value = 0;
	};
	struct QuerySortMaskComp6 {
		uint32_t value = 0;
	};
	struct QuerySortMaskComp7 {
		uint32_t value = 0;
	};
	struct QuerySortMaskComp8 {
		uint32_t value = 0;
	};
	struct QuerySortMaskComp9 {
		uint32_t value = 0;
	};
	struct QuerySortMaskComp10 {
		uint32_t value = 0;
	};
	struct QuerySortMaskComp11 {
		uint32_t value = 0;
	};

	//! Computes expected readWriteMask from the compiled sorted terms array.
	//! \param ctxData Compiled query data after canonical sorting.
	//! \return Bitmask with bit i set iff terms[i] requests write access.
	uint16_t expected_read_write_mask(const ecs::QueryCtx::Data& ctxData) {
		uint16_t mask = 0;
		const auto terms = ctxData.terms_view();
		GAIA_FOR((uint32_t)terms.size()) {
			if (terms[i].access == ecs::QueryAccess::Write)
				mask |= (uint16_t)(1U << i);
		}
		return mask;
	}

	//! Computes expected semantic-Is masks from the compiled sorted terms array.
	//! \param world Parent world owning the entities.
	//! \param ctxData Compiled query data after canonical sorting.
	//! \param outMask0 Expected bitmask for non-pair ids and pair relations.
	//! \param outMask1 Expected bitmask for pair targets.
	void expected_as_masks(
			const ecs::World& world, const ecs::QueryCtx::Data& ctxData, uint32_t& outMask0, uint32_t& outMask1) {
		outMask0 = 0;
		outMask1 = 0;
		const auto terms = ctxData.terms_view();
		GAIA_FOR((uint32_t)terms.size()) {
			const auto& term = terms[i];
			const auto id = term.id;
			const bool isDirectIsTerm = term.src == ecs::EntityBad && term.entTrav == ecs::EntityBad &&
																	!ecs::term_has_variables(term) && term.matchKind != ecs::QueryMatchKind::Direct &&
																	id.pair() && id.id() == ecs::Is.id() && !ecs::is_wildcard(id.gen()) &&
																	!ecs::is_variable((ecs::EntityId)id.gen());
			if (isDirectIsTerm)
				continue;

			const bool allowSemanticIs =
					!(term.matchKind == ecs::QueryMatchKind::Direct && id.pair() && id.id() == ecs::Is.id() &&
						!ecs::is_wildcard(id.gen()));
			if (!allowSemanticIs)
				continue;

			if (!id.pair()) {
				if (ecs::is_base(world, id))
					outMask0 |= (1U << i);
			} else {
				if (!ecs::is_wildcard(id.id()) && ecs::is_base(world, ecs::pair_rel(world, id)))
					outMask0 |= (1U << i);
				if (!ecs::is_wildcard(id.gen()) && ecs::is_base(world, ecs::pair_tgt(world, id)))
					outMask1 |= (1U << i);
			}
		}
	}
} // namespace

template <typename TQuery>
void Test_Query_Equality() {
	constexpr bool UseCachedQuery = use_cached_query_v<TQuery>;
	constexpr uint32_t N = 100;

	auto verify = [&](auto& q1, auto& q2, auto& q3, auto& q4) {
		CHECK(q1.count() == q2.count());
		CHECK(q1.count() == q3.count());
		CHECK(q1.count() == q4.count());

		cnt::darr<ecs::Entity> ents1, ents2, ents3, ents4;
		q1.arr(ents1);
		q2.arr(ents2);
		q3.arr(ents3);
		q4.arr(ents4);
		CHECK(ents1.size() == ents2.size());
		CHECK(ents1.size() == ents3.size());
		CHECK(ents1.size() == ents4.size());

		uint32_t i = 0;
		for (auto e: ents1) {
			CHECK(e == ents2[i]);
			++i;
		}
		i = 0;
		for (auto e: ents1) {
			CHECK(e == ents3[i]);
			++i;
		}
		i = 0;
		for (auto e: ents1) {
			CHECK(e == ents4[i]);
			++i;
		}
	};

	SUBCASE("2 components") {
		TestWorld twld;
		GAIA_FOR(N) {
			auto e = wld.add();
			wld.add<Position>(e);
			wld.add<Rotation>(e);
		}

		auto p = wld.add<Position>().entity;
		auto r = wld.add<Rotation>().entity;

		auto qq1 = make_query<UseCachedQuery>(wld).template all<Position>().template all<Rotation>();
		auto qq2 = make_query<UseCachedQuery>(wld).template all<Rotation>().template all<Position>();
		auto qq3 = make_query<UseCachedQuery>(wld).all(p).all(r);
		auto qq4 = make_query<UseCachedQuery>(wld).all(r).all(p);
		verify(qq1, qq2, qq3, qq4);

		auto qq1_ = make_query<UseCachedQuery>(wld).add("Position, Rotation");
		auto qq2_ = make_query<UseCachedQuery>(wld).add("Rotation, Position");
		auto qq3_ = make_query<UseCachedQuery>(wld).add("Position").add("Rotation");
		auto qq4_ = make_query<UseCachedQuery>(wld).add("Rotation").add("Position");
		verify(qq1_, qq2_, qq3_, qq4_);
	}
	SUBCASE("4 components") {
		TestWorld twld;
		GAIA_FOR(N) {
			auto e = wld.add();
			wld.add<Position>(e);
			wld.add<Rotation>(e);
			wld.add<Acceleration>(e);
			wld.add<Something>(e);
		}

		auto p = wld.add<Position>().entity;
		auto r = wld.add<Rotation>().entity;
		auto a = wld.add<Acceleration>().entity;
		auto s = wld.add<Something>().entity;

		auto qq1 = make_query<UseCachedQuery>(wld)
									 .template all<Position>()
									 .template all<Rotation>()
									 .template all<Acceleration>()
									 .template all<Something>();
		auto qq2 = make_query<UseCachedQuery>(wld)
									 .template all<Rotation>()
									 .template all<Something>()
									 .template all<Position>()
									 .template all<Acceleration>();
		auto qq3 = make_query<UseCachedQuery>(wld).all(p).all(r).all(a).all(s);
		auto qq4 = make_query<UseCachedQuery>(wld).all(r).all(p).all(s).all(a);
		verify(qq1, qq2, qq3, qq4);

		auto qq1_ = make_query<UseCachedQuery>(wld).add("Position, Rotation, Acceleration, Something");
		auto qq2_ = make_query<UseCachedQuery>(wld).add("Rotation, Something, Position, Acceleration");
		auto qq3_ = make_query<UseCachedQuery>(wld).add("Position").add("Rotation").add("Acceleration").add("Something");
		auto qq4_ = make_query<UseCachedQuery>(wld).add("Rotation").add("Position").add("Something").add("Acceleration");
		verify(qq1_, qq2_, qq3_, qq4_);
	}
}

TEST_CASE("Query - equality") {
	SUBCASE("Cached query") {
		Test_Query_Equality<ecs::Query>();
	}
	SUBCASE("Non-cached query") {
		Test_Query_Equality<QueryUncached>();
	}
}

template <typename TQuery>
void Test_Query_Reset() {
	constexpr bool UseCachedQuery = use_cached_query_v<TQuery>;

	TestWorld twld;
	auto wolf = wld.add();
	auto rabbit = wld.add();
	auto carrot = wld.add();
	auto eats = wld.add();

	wld.add(rabbit, {eats, carrot});
	wld.add(wolf, {eats, rabbit});

	auto q1 =
			make_query<UseCachedQuery>(wld).add({ecs::QueryOpKind::All, ecs::QueryAccess::None, ecs::Pair(eats, carrot)});
	auto q2 = make_query<UseCachedQuery>(wld).add("(%e, %e)", eats.value(), carrot.value());

	auto check_queries = [&]() {
		const auto cnt1 = q1.count();
		CHECK(cnt1 == 1);
		const auto cnt2 = q2.count();
		CHECK(cnt2 == 1);
	};

	check_queries();

	q1.reset();
	check_queries();

	q2.reset();
	check_queries();

	q1.reset();
	q2.reset();
	check_queries();
}

TEST_CASE("Query - delete") {
	SUBCASE("Cached query") {
		Test_Query_Reset<ecs::Query>();
	}
	SUBCASE("Cached query") {
		Test_Query_Reset<QueryUncached>();
	}
}

TEST_CASE("Query - delete from cache") {
	TestWorld twld;
	auto wolf = wld.add();
	auto rabbit = wld.add();
	auto carrot = wld.add();
	auto eats = wld.add();

	wld.add(rabbit, {eats, carrot});
	wld.add(wolf, {eats, rabbit});

	auto q1 = wld.query()
								.scope(ecs::QueryCacheScope::Shared)
								.add({ecs::QueryOpKind::All, ecs::QueryAccess::None, ecs::Pair(eats, carrot)});
	auto q2 = wld.query().scope(ecs::QueryCacheScope::Shared).add("(%e, %e)", eats.value(), carrot.value());

	{
		const auto cnt1 = q1.count();
		CHECK(cnt1 == 1);
		const auto cnt2 = q2.count();
		CHECK(cnt2 == 1);
	};

	q1.destroy();
	{
		const auto cnt1 = q1.count();
		CHECK(cnt1 == 1);
		const auto cnt2 = q2.count();
		CHECK(cnt2 == 1);
	}
	q2.destroy();
	{
		const auto cnt1 = q1.count();
		CHECK(cnt1 == 0);
		const auto cnt2 = q2.count();
		CHECK(cnt2 == 0);
	}
}

template <typename TQuery>
void Test_Query_CopyMoveLifecycle() {
	constexpr bool UseCachedQuery = use_cached_query_v<TQuery>;

	TestWorld twld;

	const auto e0 = wld.add();
	const auto e1 = wld.add();
	const auto e2 = wld.add();

	wld.add<Position>(e0, {1.0f, 0.0f, 0.0f});
	wld.add<Position>(e1, {2.0f, 0.0f, 0.0f});
	wld.add<Rotation>(e2, {3.0f, 0.0f, 0.0f, 1.0f});

	auto q = make_query<UseCachedQuery>(wld).template all<Position>();
	CHECK(q.count() == 2);
	CHECK(q.is_cached() == UseCachedQuery);

	auto qCopy(q);
	CHECK(qCopy.count() == 2);
	CHECK(qCopy.is_cached() == UseCachedQuery);

	q.destroy();
	CHECK(qCopy.count() == 2);
	CHECK(qCopy.is_cached() == UseCachedQuery);

	auto qMoved(GAIA_MOV(qCopy));
	CHECK(qMoved.count() == 2);
	CHECK(qMoved.is_cached() == UseCachedQuery);

	auto qAssigned = make_query<UseCachedQuery>(wld).template all<Rotation>();
	CHECK(qAssigned.count() == 1);
	qAssigned = qMoved;
	CHECK(qAssigned.count() == 2);
	CHECK(qAssigned.is_cached() == UseCachedQuery);

	auto qMoveAssigned = make_query<UseCachedQuery>(wld).template all<Acceleration>();
	CHECK(qMoveAssigned.count() == 0);
	qMoveAssigned = GAIA_MOV(qAssigned);
	CHECK(qMoveAssigned.count() == 2);
	CHECK(qMoveAssigned.is_cached() == UseCachedQuery);

	qMoveAssigned.destroy();
	CHECK(qMoveAssigned.count() == 2);
	CHECK(qMoveAssigned.is_cached() == UseCachedQuery);
}

TEST_CASE("Query - copy and move lifecycle") {
	SUBCASE("Cached query") {
		Test_Query_CopyMoveLifecycle<ecs::Query>();
	}
	SUBCASE("Non-cached query") {
		Test_Query_CopyMoveLifecycle<QueryUncached>();
	}
}

template <typename TQuery>
void Test_Query_CopyMovePreservesRuntimeCaches() {
	constexpr bool UseCachedQuery = use_cached_query_v<TQuery>;

	TestWorld twld;

	const auto root = wld.add();
	const auto child = wld.add();
	const auto leaf = wld.add();

	wld.child(child, root);
	wld.child(leaf, child);
	wld.add<Position>(root, {0.0f, 0.0f, 0.0f});
	wld.add<Position>(child, {1.0f, 0.0f, 0.0f});
	wld.add<Position>(leaf, {2.0f, 0.0f, 0.0f});

	auto check_traversal = [&](auto& query) {
		cnt::darr<ecs::Entity> ents;
		query.order_by(ecs::ChildOf, ecs::TravOrder::Down).each([&](ecs::Entity entity) {
			ents.push_back(entity);
		});

		CHECK(ents.size() == 3);
		if (ents.size() == 3) {
			CHECK(ents[0] == root);
			CHECK(ents[1] == child);
			CHECK(ents[2] == leaf);
		}
		CHECK(query.is_cached() == UseCachedQuery);
	};

	auto qTraversal = make_query<UseCachedQuery>(wld).template all<Position>();
	check_traversal(qTraversal);
	check_traversal(qTraversal);

	auto qTraversalCopy(qTraversal);
	check_traversal(qTraversalCopy);

	auto qTraversalMoved(GAIA_MOV(qTraversalCopy));
	check_traversal(qTraversalMoved);

	auto qTraversalAssigned = make_query<UseCachedQuery>(wld).template all<Rotation>();
	qTraversalAssigned = qTraversal;
	check_traversal(qTraversalAssigned);

	auto qTraversalMoveAssigned = make_query<UseCachedQuery>(wld).template all<Acceleration>();
	qTraversalMoveAssigned = GAIA_MOV(qTraversalAssigned);
	check_traversal(qTraversalMoveAssigned);

	const auto base = wld.add();
	const auto derived = wld.add();
	const auto grandchild = wld.add();

	wld.as(derived, base);
	wld.as(grandchild, derived);
	wld.add<Position>(derived, {10.0f, 0.0f, 0.0f});
	wld.add<Position>(grandchild, {20.0f, 0.0f, 0.0f});

	auto check_is = [&](auto& query) {
		cnt::darr<ecs::Entity> ents;
		query.each([&](ecs::Entity entity) {
			ents.push_back(entity);
		});

		CHECK(ents.size() == 2);
		CHECK(core::has(ents, derived));
		CHECK(core::has(ents, grandchild));
		CHECK(query.is_cached() == UseCachedQuery);
	};

	auto qIs = make_query<UseCachedQuery>(wld).template all<Position>().is(base);
	check_is(qIs);
	check_is(qIs);

	auto qIsCopy(qIs);
	check_is(qIsCopy);

	auto qIsMoved(GAIA_MOV(qIsCopy));
	check_is(qIsMoved);

	auto qIsAssigned = make_query<UseCachedQuery>(wld).template all<Rotation>();
	qIsAssigned = qIs;
	check_is(qIsAssigned);

	auto qIsMoveAssigned = make_query<UseCachedQuery>(wld).template all<Acceleration>();
	qIsMoveAssigned = GAIA_MOV(qIsAssigned);
	check_is(qIsMoveAssigned);
}

TEST_CASE("Query - copy and move preserve runtime caches") {
	SUBCASE("Cached query") {
		Test_Query_CopyMovePreservesRuntimeCaches<ecs::Query>();
	}
	SUBCASE("Non-cached query") {
		Test_Query_CopyMovePreservesRuntimeCaches<QueryUncached>();
	}
}

TEST_CASE("Query - semantic Is cached runs refresh after descendant changes") {
	TestWorld twld;

	const auto root = wld.add();
	const auto child = wld.add();
	wld.as(child, root);
	wld.add<Position>(child, {1.0f, 0.0f, 0.0f});

	auto q = wld.query().all<Position>().is(root);
	auto sum_query = [&]() {
		uint32_t hits = 0;
		float sum = 0.0f;
		q.each([&](ecs::Iter& it) {
			auto posView = it.view<Position>();
			GAIA_EACH(it) {
				++hits;
				sum += posView[i].x;
			}
		});
		return std::pair{hits, sum};
	};

	auto [hitsInitial, sumInitial] = sum_query();
	CHECK(hitsInitial == 1);
	CHECK(sumInitial == doctest::Approx(1.0f));

	auto [hitsCached, sumCached] = sum_query();
	CHECK(hitsCached == 1);
	CHECK(sumCached == doctest::Approx(1.0f));

	const auto grandchild = wld.add();
	wld.as(grandchild, child);
	wld.add<Position>(grandchild, {2.0f, 0.0f, 0.0f});

	auto [hitsAdded, sumAdded] = sum_query();
	CHECK(hitsAdded == 2);
	CHECK(sumAdded == doctest::Approx(3.0f));

	wld.del<Position>(child);

	auto [hitsRemoved, sumRemoved] = sum_query();
	CHECK(hitsRemoved == 1);
	CHECK(sumRemoved == doctest::Approx(2.0f));
}

TEST_CASE("Query - Iter direct chunk-backed AoS accessors") {
	TestWorld twld;

	auto e0 = wld.add();
	auto e1 = wld.add();
	wld.add<Position>(e0, {1, 2, 3});
	wld.add<Acceleration>(e0, {10, 20, 30});
	wld.add<Position>(e1, {4, 5, 6});
	wld.add<Acceleration>(e1, {40, 50, 60});

	float readX = 0.0f;
	float readAx = 0.0f;
	auto qRead = wld.query().all<Position>().all<Acceleration>();
	qRead.each([&](ecs::Iter& it) {
		auto posView = it.view<Position>();
		auto accView = it.view<Acceleration>(1);
		GAIA_EACH(it) {
			readX += posView[i].x;
			readAx += accView[i].x;
		}
	});

	auto qWrite = wld.query().all<Position&>().all<Acceleration>();
	qWrite.each([&](ecs::Iter& it) {
		auto posView = it.view_mut<Position>();
		auto posViewByTerm = it.view_mut<Position>(0);
		auto accView = it.view<Acceleration>(1);
		GAIA_EACH(it) {
			posView[i].x += accView[i].x;
			posViewByTerm[i].y += accView[i].y;
		}
	});

	auto qScratch = wld.query().all<Position&>();
	qScratch.each([&](ecs::Iter& it) {
		auto posView = it.sview_mut<Position>();
		auto posViewByTerm = it.sview_mut<Position>(0);
		GAIA_EACH(it) {
			posView[i].z += 1.0f;
			posViewByTerm[i].z += 1.0f;
		}
	});

	CHECK(readX == doctest::Approx(5.0f));
	CHECK(readAx == doctest::Approx(50.0f));

	const auto p0 = wld.get<Position>(e0);
	CHECK(p0.x == doctest::Approx(11.0f));
	CHECK(p0.y == doctest::Approx(22.0f));
	CHECK(p0.z == doctest::Approx(5.0f));

	const auto p1 = wld.get<Position>(e1);
	CHECK(p1.x == doctest::Approx(44.0f));
	CHECK(p1.y == doctest::Approx(55.0f));
	CHECK(p1.z == doctest::Approx(8.0f));
}

TEST_CASE("Query - Iter direct chunk-backed SoA accessors") {
	TestWorld twld;

	auto e0 = wld.add();
	auto e1 = wld.add();
	wld.add<PositionSoA>(e0, {1, 2, 3});
	wld.add<RotationSoA>(e0, {10, 20, 30, 40});
	wld.add<PositionSoA>(e1, {4, 5, 6});
	wld.add<RotationSoA>(e1, {50, 60, 70, 80});

	float readX = 0.0f;
	float readW = 0.0f;
	auto qRead = wld.query().all<PositionSoA>().all<RotationSoA>();
	qRead.each([&](ecs::Iter& it) {
		auto posView = it.view<PositionSoA>();
		auto rotView = it.view<RotationSoA>(1);
		auto xs = posView.template get<0>();
		auto ws = rotView.template get<3>();
		GAIA_EACH(it) {
			readX += xs[i];
			readW += ws[i];
		}
	});

	auto qWriteRows = wld.query().all<PositionSoA&>().all<RotationSoA>();
	qWriteRows.each([&](ecs::Iter& it) {
		auto posView = it.view_mut<PositionSoA>();
		auto rotView = it.view<RotationSoA>(1);
		auto ws = rotView.template get<3>();
		GAIA_EACH(it) {
			auto row = (PositionSoA)posView[i];
			row.x += ws[i];
			row.z += 1.0f;
			posView[i] = row;
		}
	});

	auto qWriteFields = wld.query().all<PositionSoA&>();
	qWriteFields.each([&](ecs::Iter& it) {
		auto posView = it.view_mut<PositionSoA>(0);
		auto ys = posView.template set<1>();
		GAIA_EACH(it) {
			ys[i] += 10.0f;
		}
	});

	auto qScratch = wld.query().all<PositionSoA&>();
	qScratch.each([&](ecs::Iter& it) {
		auto posView = it.sview_mut<PositionSoA>(0);
		auto zs = posView.template set<2>();
		GAIA_EACH(it) {
			zs[i] += 2.0f;
		}
	});

	CHECK(readX == doctest::Approx(5.0f));
	CHECK(readW == doctest::Approx(120.0f));

	const auto p0 = wld.get<PositionSoA>(e0);
	CHECK(p0.x == doctest::Approx(41.0f));
	CHECK(p0.y == doctest::Approx(12.0f));
	CHECK(p0.z == doctest::Approx(6.0f));

	const auto p1 = wld.get<PositionSoA>(e1);
	CHECK(p1.x == doctest::Approx(84.0f));
	CHECK(p1.y == doctest::Approx(15.0f));
	CHECK(p1.z == doctest::Approx(9.0f));
}

TEST_CASE("Query - Iter direct chunk-backed any accessors") {
	SUBCASE("AoS") {
		TestWorld twld;

		auto e0 = wld.add();
		auto e1 = wld.add();
		wld.add<Position>(e0, {1, 2, 3});
		wld.add<Acceleration>(e0, {10, 20, 30});
		wld.add<Position>(e1, {4, 5, 6});
		wld.add<Acceleration>(e1, {40, 50, 60});

		float readX = 0.0f;
		float readAx = 0.0f;
		auto qRead = wld.query().all<Position>().all<Acceleration>();
		qRead.each([&](ecs::Iter& it) {
			auto posView = it.view_any<Position>();
			auto accView = it.view_any<Acceleration>(1);
			CHECK(posView.data() != nullptr);
			CHECK(accView.data() != nullptr);
			GAIA_EACH(it) {
				readX += posView[i].x;
				readAx += accView[i].x;
			}
		});

		auto qWrite = wld.query().all<Position&>().all<Acceleration>();
		qWrite.each([&](ecs::Iter& it) {
			auto posAny = it.view_any_mut<Position>();
			auto posAnyByTerm = it.view_any_mut<Position>(0);
			auto accView = it.view_any<Acceleration>(1);
			CHECK(posAny.data() != nullptr);
			CHECK(posAnyByTerm.data() != nullptr);
			GAIA_EACH(it) {
				posAny[i].x += accView[i].x;
				posAnyByTerm[i].y += accView[i].y;
			}
		});

		CHECK(readX == doctest::Approx(5.0f));
		CHECK(readAx == doctest::Approx(50.0f));

		const auto p0 = wld.get<Position>(e0);
		CHECK(p0.x == doctest::Approx(11.0f));
		CHECK(p0.y == doctest::Approx(22.0f));
		CHECK(p0.z == doctest::Approx(3.0f));

		const auto p1 = wld.get<Position>(e1);
		CHECK(p1.x == doctest::Approx(44.0f));
		CHECK(p1.y == doctest::Approx(55.0f));
		CHECK(p1.z == doctest::Approx(6.0f));
	}

	SUBCASE("SoA") {
		TestWorld twld;

		auto e0 = wld.add();
		auto e1 = wld.add();
		wld.add<PositionSoA>(e0, {1, 2, 3});
		wld.add<RotationSoA>(e0, {10, 20, 30, 40});
		wld.add<PositionSoA>(e1, {4, 5, 6});
		wld.add<RotationSoA>(e1, {50, 60, 70, 80});

		float readX = 0.0f;
		float readW = 0.0f;
		auto qRead = wld.query().all<PositionSoA>().all<RotationSoA>();
		qRead.each([&](ecs::Iter& it) {
			auto posView = it.view_any<PositionSoA>(0);
			auto rotView = it.view_any<RotationSoA>(1);
			auto xs = posView.template get<0>();
			auto ws = rotView.template get<3>();
			GAIA_EACH(it) {
				readX += xs[i];
				readW += ws[i];
			}
		});

		auto qWriteRows = wld.query().all<PositionSoA&>().all<RotationSoA>();
		qWriteRows.each([&](ecs::Iter& it) {
			auto posView = it.view_any_mut<PositionSoA>();
			auto rotView = it.view_any<RotationSoA>(1);
			auto xs = posView.template set<0>();
			auto zs = posView.template set<2>();
			auto ws = rotView.template get<3>();
			GAIA_EACH(it) {
				xs[i] += ws[i];
				zs[i] += 1.0f;
			}
		});

		auto qWriteFields = wld.query().all<PositionSoA&>();
		qWriteFields.each([&](ecs::Iter& it) {
			auto posView = it.view_any_mut<PositionSoA>(0);
			auto ys = posView.template set<1>();
			GAIA_EACH(it) {
				ys[i] += 10.0f;
			}
		});

		CHECK(readX == doctest::Approx(5.0f));
		CHECK(readW == doctest::Approx(120.0f));

		const auto p0 = wld.get<PositionSoA>(e0);
		CHECK(p0.x == doctest::Approx(41.0f));
		CHECK(p0.y == doctest::Approx(12.0f));
		CHECK(p0.z == doctest::Approx(4.0f));

		const auto p1 = wld.get<PositionSoA>(e1);
		CHECK(p1.x == doctest::Approx(84.0f));
		CHECK(p1.y == doctest::Approx(15.0f));
		CHECK(p1.z == doctest::Approx(7.0f));
	}
}

TEST_CASE("Query - Iter auto view accessors") {
	SUBCASE("AoS") {
		TestWorld twld;

		auto e0 = wld.add();
		auto e1 = wld.add();
		wld.add<Position>(e0, {1, 2, 3});
		wld.add<Acceleration>(e0, {10, 20, 30});
		wld.add<Position>(e1, {4, 5, 6});
		wld.add<Acceleration>(e1, {40, 50, 60});

		float readX = 0.0f;
		float readAx = 0.0f;
		auto qRead = wld.query().all<Position>().all<Acceleration>();
		qRead.each([&](ecs::Iter& it) {
			auto posView = it.view_auto<Position>();
			auto accView = it.view_auto<Acceleration>();
			GAIA_EACH(it) {
				readX += posView[i].x;
				readAx += accView[i].x;
			}
		});

		auto qWrite = wld.query().all<Position&>().all<Acceleration>();
		qWrite.each([&](ecs::Iter& it) {
			auto posView = it.view_auto_any<Position&>();
			auto posViewDirect = it.view_auto<Position&>();
			auto posScratch = it.sview_auto_any<Position&>();
			auto posScratchDirect = it.sview_auto<Position&>();
			auto accView = it.view_auto<Acceleration>();
			GAIA_EACH(it) {
				posView[i].x += accView[i].x;
				posViewDirect[i].y += accView[i].y;
				posScratch[i].z += 1.0f;
				posScratchDirect[i].z += 1.0f;
			}
		});

		CHECK(readX == doctest::Approx(5.0f));
		CHECK(readAx == doctest::Approx(50.0f));

		const auto p0 = wld.get<Position>(e0);
		CHECK(p0.x == doctest::Approx(11.0f));
		CHECK(p0.y == doctest::Approx(22.0f));
		CHECK(p0.z == doctest::Approx(5.0f));

		const auto p1 = wld.get<Position>(e1);
		CHECK(p1.x == doctest::Approx(44.0f));
		CHECK(p1.y == doctest::Approx(55.0f));
		CHECK(p1.z == doctest::Approx(8.0f));
	}

	SUBCASE("SoA") {
		TestWorld twld;

		auto e0 = wld.add();
		auto e1 = wld.add();
		wld.add<PositionSoA>(e0, {1, 2, 3});
		wld.add<RotationSoA>(e0, {10, 20, 30, 40});
		wld.add<PositionSoA>(e1, {4, 5, 6});
		wld.add<RotationSoA>(e1, {50, 60, 70, 80});

		float readX = 0.0f;
		float readW = 0.0f;
		auto qRead = wld.query().all<PositionSoA>().all<RotationSoA>();
		qRead.each([&](ecs::Iter& it) {
			auto posView = it.view_auto_any<PositionSoA>();
			auto rotView = it.view_auto<RotationSoA>();
			auto xs = posView.template get<0>();
			auto ws = rotView.template get<3>();
			GAIA_EACH(it) {
				readX += xs[i];
				readW += ws[i];
			}
		});

		auto qWrite = wld.query().all<PositionSoA&>().all<RotationSoA>();
		qWrite.each([&](ecs::Iter& it) {
			auto posView = it.view_auto_any<PositionSoA&>();
			auto posViewDirect = it.view_auto<PositionSoA&>();
			auto posScratch = it.sview_auto_any<PositionSoA&>();
			auto posScratchDirect = it.sview_auto<PositionSoA&>();
			auto rotView = it.view_auto_any<RotationSoA>();
			auto ws = rotView.template get<3>();
			auto xs = posView.template set<0>();
			auto ys = posViewDirect.template set<1>();
			auto zs = posScratch.template set<2>();
			auto xsDirect = posScratchDirect.template set<0>();
			GAIA_EACH(it) {
				xs[i] += ws[i];
				ys[i] += 10.0f;
				zs[i] += 1.0f;
				xsDirect[i] += 2.0f;
			}
		});

		CHECK(readX == doctest::Approx(5.0f));
		CHECK(readW == doctest::Approx(120.0f));

		const auto p0 = wld.get<PositionSoA>(e0);
		CHECK(p0.x == doctest::Approx(43.0f));
		CHECK(p0.y == doctest::Approx(12.0f));
		CHECK(p0.z == doctest::Approx(4.0f));

		const auto p1 = wld.get<PositionSoA>(e1);
		CHECK(p1.x == doctest::Approx(86.0f));
		CHECK(p1.y == doctest::Approx(15.0f));
		CHECK(p1.z == doctest::Approx(7.0f));
	}
}

TEST_CASE("Query - 9 to 12 term canonical sort preserves readWriteMask") {
	auto run_case = [](bool useCached) {
		TestWorld twld;

		const ecs::Entity compIds[ecs::MAX_ITEMS_IN_QUERY] = {
				wld.add<QuerySortMaskComp0>().entity,	 wld.add<QuerySortMaskComp1>().entity,
				wld.add<QuerySortMaskComp2>().entity,	 wld.add<QuerySortMaskComp3>().entity,
				wld.add<QuerySortMaskComp4>().entity,	 wld.add<QuerySortMaskComp5>().entity,
				wld.add<QuerySortMaskComp6>().entity,	 wld.add<QuerySortMaskComp7>().entity,
				wld.add<QuerySortMaskComp8>().entity,	 wld.add<QuerySortMaskComp9>().entity,
				wld.add<QuerySortMaskComp10>().entity, wld.add<QuerySortMaskComp11>().entity};

		// Verify component ids are strictly ordered so reverse authoring triggers cross-byte swaps.
		GAIA_FOR(ecs::MAX_ITEMS_IN_QUERY - 1) {
			CHECK(compIds[i] < compIds[i + 1]);
		}

		const auto entity = wld.add();
		wld.add<QuerySortMaskComp0>(entity, {1});
		wld.add<QuerySortMaskComp1>(entity, {2});
		wld.add<QuerySortMaskComp2>(entity, {3});
		wld.add<QuerySortMaskComp3>(entity, {4});
		wld.add<QuerySortMaskComp4>(entity, {5});
		wld.add<QuerySortMaskComp5>(entity, {6});
		wld.add<QuerySortMaskComp6>(entity, {7});
		wld.add<QuerySortMaskComp7>(entity, {8});
		wld.add<QuerySortMaskComp8>(entity, {9});
		wld.add<QuerySortMaskComp9>(entity, {10});
		wld.add<QuerySortMaskComp10>(entity, {11});
		wld.add<QuerySortMaskComp11>(entity, {12});

		// 12-term typed query authored in reverse id order with writes on both <8 and >=8 sorted slots.
		{
			auto q = useCached ? wld.query() : wld.uquery();
			q.all<QuerySortMaskComp11&>()
					.all<QuerySortMaskComp10>()
					.all<QuerySortMaskComp9&>()
					.all<QuerySortMaskComp8>()
					.all<QuerySortMaskComp7>()
					.all<QuerySortMaskComp6>()
					.all<QuerySortMaskComp5&>()
					.all<QuerySortMaskComp4>()
					.all<QuerySortMaskComp3>()
					.all<QuerySortMaskComp2>()
					.all<QuerySortMaskComp1>()
					.all<QuerySortMaskComp0&>();

			auto& qi = q.fetch();
			const auto& ctxData = qi.ctx().data;
			CHECK(ctxData.idsCnt == 12);

			GAIA_FOR(12U) {
				CHECK(ctxData.ids[i] == compIds[i]);
			}

			const uint16_t expectedMask = (1U << 0) | (1U << 5) | (1U << 9) | (1U << 11);
			CHECK(ctxData.readWriteMask == expectedMask);
			CHECK(ctxData.readWriteMask == expected_read_write_mask(ctxData));

			CHECK(qi.has_all<QuerySortMaskComp0&>());
			CHECK_FALSE(qi.has_all<QuerySortMaskComp0>());
			CHECK(qi.has_all<QuerySortMaskComp5&>());
			CHECK_FALSE(qi.has_all<QuerySortMaskComp5>());
			CHECK(qi.has_all<QuerySortMaskComp8>());
			CHECK_FALSE(qi.has_all<QuerySortMaskComp8&>());
			CHECK(qi.has_all<QuerySortMaskComp9&>());
			CHECK_FALSE(qi.has_all<QuerySortMaskComp9>());
			CHECK(qi.has_all<QuerySortMaskComp10>());
			CHECK_FALSE(qi.has_all<QuerySortMaskComp10&>());
			CHECK(qi.has_all<QuerySortMaskComp11&>());
			CHECK_FALSE(qi.has_all<QuerySortMaskComp11>());

			uint32_t matched = 0;
			q.each([&](ecs::Iter& it) {
				auto v0 = it.view_mut<QuerySortMaskComp0>();
				auto v11 = it.view_mut<QuerySortMaskComp11>();
				GAIA_EACH(it) {
					v0[i].value += 100;
					v11[i].value += 200;
					++matched;
				}
			});
			CHECK(matched == 1);
			CHECK(wld.get<QuerySortMaskComp0>(entity).value == 101);
			CHECK(wld.get<QuerySortMaskComp11>(entity).value == 212);
		}

		// High-bit-only write authored at index 0 and sorted to indices 8..11 across 9..12 terms.
		for (uint32_t termCount = 9; termCount <= ecs::MAX_ITEMS_IN_QUERY; ++termCount) {
			CAPTURE(termCount);
			auto q = useCached ? wld.query() : wld.uquery();
			for (uint32_t idx = termCount; idx-- > 0;) {
				ecs::QueryTermOptions opts;
				if (idx == termCount - 1)
					opts.write();
				q.all(compIds[idx], opts);
			}

			auto& qi = q.fetch();
			const auto& ctxData = qi.ctx().data;
			CHECK(ctxData.idsCnt == termCount);
			CHECK(ctxData.readWriteMask == (uint16_t)(1U << (termCount - 1)));
			CHECK(ctxData.readWriteMask == expected_read_write_mask(ctxData));
			CHECK(q.count() == 1);
		}
	};

	SUBCASE("Cached") {
		run_case(true);
	}
	SUBCASE("Uncached") {
		run_case(false);
	}
}

TEST_CASE("Query - 9 to 12 term canonical sort preserves as_mask_0 and as_mask_1") {
	auto run_case = [](bool useCached) {
		SUBCASE("Semantic Pair(All, base) as_mask_1 sorted from low index to bit 8..11") {
			for (uint32_t termCount = 9; termCount <= ecs::MAX_ITEMS_IN_QUERY; ++termCount) {
				CAPTURE(termCount);
				TestWorld twld;

				ecs::Entity tags[ecs::MAX_ITEMS_IN_QUERY]{};
				GAIA_FOR(termCount - 1) {
					tags[i] = wld.add();
				}

				const auto base = wld.add();
				const auto derived = wld.add();
				wld.as(derived, base);

				const auto plain = wld.add();
				const auto matched = wld.add();
				GAIA_FOR(termCount - 1) {
					wld.add(matched, tags[i]);
				}
				wld.add(matched, derived);
				wld.as(matched, plain);

				// Author Pair(All, base) at bit 0 before non-pair tags so canonical sort moves it to bit termCount - 1 (>= 8).
				auto q = useCached ? wld.query() : wld.uquery();
				q.all(ecs::Pair(ecs::All, base));
				for (uint32_t i = termCount - 1; i-- > 0;) {
					q.all(tags[i]);
				}

				auto& qi = q.fetch();
				const auto& ctxData = qi.ctx().data;
				uint32_t expected0 = 0;
				uint32_t expected1 = 0;
				expected_as_masks(wld, ctxData, expected0, expected1);

				CHECK(ctxData.idsCnt == termCount);
				CHECK(ctxData.ids[termCount - 1] == (ecs::Entity)ecs::Pair(ecs::All, base));
				CHECK(ctxData.as_mask_0 == 0U);
				CHECK(ctxData.as_mask_1 == (1U << (termCount - 1)));
				CHECK(ctxData.as_mask_0 == expected0);
				CHECK(ctxData.as_mask_1 == expected1);
				CHECK(qi.direct_create_archetype_match_uses_is());
				CHECK(q.count() == 1);
				expect_exact_entities(q, {matched});
			}
		}

		SUBCASE("Single-entity is_base term sorted from low index to bit 8..11") {
			for (uint32_t termCount = 9; termCount <= ecs::MAX_ITEMS_IN_QUERY; ++termCount) {
				CAPTURE(termCount);
				TestWorld twld;

				ecs::Entity tags[ecs::MAX_ITEMS_IN_QUERY]{};
				GAIA_FOR(termCount - 1) {
					tags[i] = wld.add();
				}

				const auto base = wld.add();
				const auto derived = wld.add();
				wld.as(derived, base);
				CHECK(tags[termCount - 2] < base);

				const auto matched = wld.add();
				GAIA_FOR(termCount - 1) {
					wld.add(matched, tags[i]);
				}
				wld.add(matched, base);

				// Author base at bit 0 before lower-id tags so canonical sort moves base to bit termCount - 1 (>= 8).
				auto q = useCached ? wld.query() : wld.uquery();
				q.all(base);
				for (uint32_t i = termCount - 1; i-- > 0;) {
					q.all(tags[i]);
				}

				auto& qi = q.fetch();
				const auto& ctxData = qi.ctx().data;
				uint32_t expected0 = 0;
				uint32_t expected1 = 0;
				expected_as_masks(wld, ctxData, expected0, expected1);

				CHECK(ctxData.idsCnt == termCount);
				CHECK(ctxData.ids[termCount - 1] == base);
				CHECK(ctxData.as_mask_0 == (1U << (termCount - 1)));
				CHECK(ctxData.as_mask_1 == 0U);
				CHECK(ctxData.as_mask_0 == expected0);
				CHECK(ctxData.as_mask_1 == expected1);
				CHECK(qi.direct_create_archetype_match_uses_is());
				CHECK(q.count() == 1);
				expect_exact_entities(q, {matched});
			}
		}

		SUBCASE("Pair as_mask_0 and as_mask_1 sorted across low and high bits") {
			TestWorld twld;

			const auto baseRel = wld.add();
			const auto derivedRel = wld.add();
			wld.as(derivedRel, baseRel);

			const auto baseTgt = wld.add();
			const auto derivedTgt = wld.add();
			wld.as(derivedTgt, baseTgt);

			const auto plainRel = wld.add();

			ecs::Entity tags[ecs::MAX_ITEMS_IN_QUERY]{};
			GAIA_FOR(11U) {
				tags[i] = wld.add();
			}

			// Pair(baseRel, baseTgt) authored at index 0 sorts to index 11 because pair entities sort after non-pairs.
			{
				const auto pairTerm = (ecs::Entity)ecs::Pair(baseRel, baseTgt);
				const auto matched = wld.add();
				GAIA_FOR(11U) {
					wld.add(matched, tags[i]);
				}
				wld.add(matched, ecs::Pair(baseRel, baseTgt));

				auto q = useCached ? wld.query() : wld.uquery();
				q.all(pairTerm);
				for (uint32_t i = 11U; i-- > 0;) {
					q.all(tags[i]);
				}

				auto& qi = q.fetch();
				const auto& ctxData = qi.ctx().data;
				uint32_t expected0 = 0;
				uint32_t expected1 = 0;
				expected_as_masks(wld, ctxData, expected0, expected1);

				CHECK(ctxData.idsCnt == 12);
				CHECK(ctxData.ids[11] == pairTerm);
				CHECK(ctxData.as_mask_0 == (1U << 11));
				CHECK(ctxData.as_mask_1 == (1U << 11));
				CHECK(ctxData.as_mask_0 == expected0);
				CHECK(ctxData.as_mask_1 == expected1);
				CHECK(q.count() == 1);
				expect_exact_entities(q, {matched});
			}

			// Pair(plainRel, baseTgt) authored at index 0 sorts to index 11, exercising as_mask_1 alone.
			{
				const auto pairTerm = (ecs::Entity)ecs::Pair(plainRel, baseTgt);
				const auto matched = wld.add();
				GAIA_FOR(11U) {
					wld.add(matched, tags[i]);
				}
				wld.add(matched, ecs::Pair(plainRel, baseTgt));

				auto q = useCached ? wld.query() : wld.uquery();
				q.all(pairTerm);
				for (uint32_t i = 11U; i-- > 0;) {
					q.all(tags[i]);
				}

				auto& qi = q.fetch();
				const auto& ctxData = qi.ctx().data;
				uint32_t expected0 = 0;
				uint32_t expected1 = 0;
				expected_as_masks(wld, ctxData, expected0, expected1);

				CHECK(ctxData.idsCnt == 12);
				CHECK(ctxData.ids[11] == pairTerm);
				CHECK(ctxData.as_mask_0 == 0U);
				CHECK(ctxData.as_mask_1 == (1U << 11));
				CHECK(ctxData.as_mask_0 == expected0);
				CHECK(ctxData.as_mask_1 == expected1);
				CHECK(q.count() == 1);
				expect_exact_entities(q, {matched});
			}

			// Pair(baseRel, baseTgt) and is(baseTgt) authored at index 11 sort down to index 0 (high -> low bit swap).
			{
				ecs::Entity highTargets[11]{};
				ecs::Entity highPairs[11]{};
				GAIA_FOR(11U) {
					highTargets[i] = wld.add();
					highPairs[i] = (ecs::Entity)ecs::Pair(plainRel, highTargets[i]);
				}
				const auto lowPair = (ecs::Entity)ecs::Pair(baseRel, baseTgt);
				CHECK(lowPair < highPairs[0]);

				const auto matched = wld.add();
				GAIA_FOR(11U) {
					wld.add(matched, ecs::Pair(plainRel, highTargets[i]));
				}
				wld.add(matched, ecs::Pair(baseRel, baseTgt));

				auto q = useCached ? wld.query() : wld.uquery();
				for (uint32_t i = 11U; i-- > 0;) {
					q.all(highPairs[i]);
				}
				q.all(lowPair);

				auto& qi = q.fetch();
				const auto& ctxData = qi.ctx().data;
				uint32_t expected0 = 0;
				uint32_t expected1 = 0;
				expected_as_masks(wld, ctxData, expected0, expected1);

				CHECK(ctxData.idsCnt == 12);
				CHECK(ctxData.ids[0] == lowPair);
				CHECK(ctxData.as_mask_0 == 0x0001U);
				CHECK(ctxData.as_mask_1 == 0x0001U);
				CHECK(ctxData.as_mask_0 == expected0);
				CHECK(ctxData.as_mask_1 == expected1);
				CHECK(q.count() == 1);
				expect_exact_entities(q, {matched});
			}

			{
				ecs::Entity highTargets[11]{};
				ecs::Entity highPairs[11]{};
				GAIA_FOR(11U) {
					highTargets[i] = wld.add();
					highPairs[i] = (ecs::Entity)ecs::Pair(plainRel, highTargets[i]);
				}
				const auto isPair = (ecs::Entity)ecs::Pair(ecs::Is, baseTgt);
				CHECK(isPair < highPairs[0]);

				const auto matched = wld.add();
				GAIA_FOR(11U) {
					wld.add(matched, ecs::Pair(plainRel, highTargets[i]));
				}
				wld.as(matched, derivedTgt);

				auto q = useCached ? wld.query() : wld.uquery();
				for (uint32_t i = 11U; i-- > 0;) {
					q.all(highPairs[i]);
				}
				q.is(baseTgt);

				auto& qi = q.fetch();
				const auto& ctxData = qi.ctx().data;
				uint32_t expected0 = 0;
				uint32_t expected1 = 0;
				expected_as_masks(wld, ctxData, expected0, expected1);

				CHECK(ctxData.idsCnt == 12);
				CHECK(ctxData.ids[0] == isPair);
				CHECK(ctxData.as_mask_0 == 0U);
				CHECK(ctxData.as_mask_1 == 0U);
				CHECK(ctxData.as_mask_0 == expected0);
				CHECK(ctxData.as_mask_1 == expected1);
				CHECK(q.count() == 1);
				expect_exact_entities(q, {matched});
			}

			// Pair(All, baseTgt) authored at index 11 sorts down to index 0, moving as_mask_1 from bit 11 to bit 0.
			{
				ecs::Entity highTargets[11]{};
				ecs::Entity highPairs[11]{};
				GAIA_FOR(11U) {
					highTargets[i] = wld.add();
					highPairs[i] = (ecs::Entity)ecs::Pair(plainRel, highTargets[i]);
				}
				const auto wildcardPair = (ecs::Entity)ecs::Pair(ecs::All, baseTgt);
				CHECK(wildcardPair < highPairs[0]);

				const auto matched = wld.add();
				GAIA_FOR(11U) {
					wld.add(matched, ecs::Pair(plainRel, highTargets[i]));
				}
				wld.add(matched, ecs::Pair(plainRel, baseTgt));

				auto q = useCached ? wld.query() : wld.uquery();
				for (uint32_t i = 11U; i-- > 0;) {
					q.all(highPairs[i]);
				}
				q.all(wildcardPair);

				auto& qi = q.fetch();
				const auto& ctxData = qi.ctx().data;
				uint32_t expected0 = 0;
				uint32_t expected1 = 0;
				expected_as_masks(wld, ctxData, expected0, expected1);

				CHECK(ctxData.idsCnt == 12);
				CHECK(ctxData.ids[0] == wildcardPair);
				CHECK(ctxData.as_mask_0 == 0U);
				CHECK(ctxData.as_mask_1 == 0x0001U);
				CHECK(ctxData.as_mask_0 == expected0);
				CHECK(ctxData.as_mask_1 == expected1);
				CHECK(q.count() == 1);
				expect_exact_entities(q, {matched});
			}

			// Mixed as_mask_0 and as_mask_1 bits across slots 0..11, including swaps within >= 8.
			{
				const auto relHigh = wld.add();
				const auto derivedRelHigh = wld.add();
				wld.as(derivedRelHigh, relHigh);

				const auto tgtA = wld.add();
				const auto tgtB = wld.add();
				const auto derivedTgtB = wld.add();
				wld.as(derivedTgtB, tgtB);
				const auto tgtC = wld.add();
				const auto tgtD = wld.add();
				const auto derivedTgtD = wld.add();
				wld.as(derivedTgtD, tgtD);

				const auto pair8 = (ecs::Entity)ecs::Pair(baseRel, tgtA);
				const auto pair9 = (ecs::Entity)ecs::Pair(plainRel, tgtB);
				const auto pair10 = (ecs::Entity)ecs::Pair(relHigh, tgtC);
				const auto pair11 = (ecs::Entity)ecs::Pair(plainRel, tgtD);

				// Ensure pairs sort after tags[0..7] and in ascending order across slots 8..11.
				CHECK(tags[7] < pair8);
				CHECK(pair8 < pair9);
				CHECK(pair9 < pair10);
				CHECK(pair10 < pair11);

				const auto matched = wld.add();
				GAIA_FOR(8U) {
					wld.add(matched, tags[i]);
				}
				wld.add(matched, ecs::Pair(baseRel, tgtA));
				wld.add(matched, ecs::Pair(plainRel, tgtB));
				wld.add(matched, ecs::Pair(relHigh, tgtC));
				wld.add(matched, ecs::Pair(plainRel, tgtD));

				auto q = useCached ? wld.query() : wld.uquery();
				q.all(pair11).all(pair10).all(pair9).all(pair8);
				for (uint32_t i = 8U; i-- > 0;) {
					q.all(tags[i]);
				}

				auto& qi = q.fetch();
				const auto& ctxData = qi.ctx().data;
				uint32_t expected0 = 0;
				uint32_t expected1 = 0;
				expected_as_masks(wld, ctxData, expected0, expected1);

				CHECK(ctxData.idsCnt == 12);
				CHECK(ctxData.ids[8] == pair8);
				CHECK(ctxData.ids[9] == pair9);
				CHECK(ctxData.ids[10] == pair10);
				CHECK(ctxData.ids[11] == pair11);
				CHECK(ctxData.as_mask_0 == ((1U << 8) | (1U << 10)));
				CHECK(ctxData.as_mask_1 == ((1U << 9) | (1U << 11)));
				CHECK(ctxData.as_mask_0 == expected0);
				CHECK(ctxData.as_mask_1 == expected1);
				CHECK(q.count() == 1);
				expect_exact_entities(q, {matched});
			}
		}
	};

	SUBCASE("Cached") {
		run_case(true);
	}
	SUBCASE("Uncached") {
		run_case(false);
	}
}

TEST_CASE("Query - deleted entity and pair endpoint terms refresh safely") {
	auto run_case = [](bool useCached) {
		TestWorld twld;

		const auto deadTag = wld.add();
		const auto deadRel = wld.add();
		const auto deadTgt = wld.add();
		const auto liveRel = wld.add();
		const auto liveTgt = wld.add();
		const auto liveChild = wld.add();
		wld.as(liveChild, liveTgt);

		const auto e = wld.add();
		wld.add(e, deadTag);
		wld.add(e, ecs::Pair(deadRel, liveTgt));
		wld.add(e, ecs::Pair(liveRel, deadTgt));
		wld.add(e, ecs::Pair(deadRel, deadTgt));

		wld.del(deadTag);
		wld.del(deadRel);
		wld.del(deadTgt);

		struct ExpectedAsMasks {
			uint32_t mask0 = 0U;
			uint32_t mask1 = 0U;
		};

		auto check_empty = [&](ecs::Entity term, ExpectedAsMasks expected) {
			auto q = useCached ? wld.query() : wld.uquery();
			q.all(term);
			auto& qi = q.fetch();
			const auto& ctxData = qi.ctx().data;
			CHECK(ctxData.as_mask_0 == expected.mask0);
			CHECK(ctxData.as_mask_1 == expected.mask1);
			CHECK(q.count() == 0);
			CHECK(q.empty());
		};

		// Pending deletion (DeleteRequested)
		check_empty(deadTag, {0U, 0U});
		check_empty(ecs::Pair(deadRel, liveTgt), {0U, 1U});
		check_empty(ecs::Pair(liveRel, deadTgt), {0U, 0U});
		check_empty(ecs::Pair(deadRel, deadTgt), {0U, 0U});

		// Finalized deletion after world update
		wld.update();
		check_empty(deadTag, {0U, 0U});
		check_empty(ecs::Pair(deadRel, liveTgt), {0U, 1U});
		check_empty(ecs::Pair(liveRel, deadTgt), {0U, 0U});
		check_empty(ecs::Pair(deadRel, deadTgt), {0U, 0U});
	};

	SUBCASE("Cached") {
		run_case(true);
	}
	SUBCASE("Uncached") {
		run_case(false);
	}
}

TEST_CASE("Query - 1024+ archetype direct-chunk typed fast path maps fields and skips disabled rows") {
	TestWorld twld;

	// Register components in a known entity-id order: Position < Acceleration < Scale.
	const auto posId = wld.add<Position>().entity;
	const auto accId = wld.add<Acceleration>().entity;
	const auto scaleId = wld.add<Scale>().entity;
	CHECK(posId < accId);
	CHECK(accId < scaleId);

	constexpr uint32_t ArchetypeCnt = 1030;
	ecs::Entity firstDisabled = ecs::EntityBad;
	ecs::Entity firstEnabled = ecs::EntityBad;
	uint32_t expectedEnabled = 0;

	for (uint32_t i = 0; i < ArchetypeCnt; ++i) {
		const auto tag = wld.add();

		// Add 1 or 2 disabled rows first so rowFirstEnabledEntity > 0 on every chunk.
		const uint32_t disabledCnt = (i % 2U == 0U) ? 2U : 1U;
		for (uint32_t d = 0; d < disabledCnt; ++d) {
			const auto eDis = wld.add();
			wld.build(eDis).add(tag).add<Position>().add<Acceleration>().add<Scale>();
			wld.set<Position>(eDis) = {-100.0f - (float)d, -101.0f, -102.0f};
			wld.set<Acceleration>(eDis) = {-200.0f - (float)d, -201.0f, -202.0f};
			wld.set<Scale>(eDis) = {-300.0f - (float)d, -301.0f, -302.0f};
			wld.enable(eDis, false);
			if (i == 0 && d == 0)
				firstDisabled = eDis;
		}

		// Add enabled row(s) with distinct component payloads.
		const uint32_t enabledCnt = (i % 3U == 0U) ? 2U : 1U;
		for (uint32_t k = 0; k < enabledCnt; ++k) {
			const auto eEn = wld.add();
			wld.build(eEn).add(tag).add<Position>().add<Acceleration>().add<Scale>();
			wld.set<Position>(eEn) = {10.0f, 11.0f, 12.0f};
			wld.set<Acceleration>(eEn) = {99.0f, 98.0f, 97.0f};
			wld.set<Scale>(eEn) = {500.0f, 501.0f, 502.0f};
			if (i == 0 && k == 0)
				firstEnabled = eEn;
			++expectedEnabled;
		}
	}

	// Author terms in reverse entity-id order so terms_view() indices differ from QueryTerm::fieldIndex.
	auto q = wld.query().all<Scale>().all<Acceleration>().all<Position>();
	CHECK(q.count() == expectedEnabled);
	CHECK(q.fetch().cache_archetype_view().size() >= 1024U);

	// 1-arg callbacks: each must read its own component column and skip disabled rows.
	{
		uint32_t seen = 0;
		q.each([&](const Position& p) {
			CHECK(p.x == doctest::Approx(10.0f));
			CHECK(p.y == doctest::Approx(11.0f));
			CHECK(p.z == doctest::Approx(12.0f));
			++seen;
		});
		CHECK(seen == expectedEnabled);
	}
	{
		uint32_t seen = 0;
		q.each([&](const Acceleration& a) {
			CHECK(a.x == doctest::Approx(99.0f));
			CHECK(a.y == doctest::Approx(98.0f));
			CHECK(a.z == doctest::Approx(97.0f));
			++seen;
		});
		CHECK(seen == expectedEnabled);
	}
	{
		uint32_t seen = 0;
		q.each([&](const Scale& s) {
			CHECK(s.x == doctest::Approx(500.0f));
			CHECK(s.y == doctest::Approx(501.0f));
			CHECK(s.z == doctest::Approx(502.0f));
			++seen;
		});
		CHECK(seen == expectedEnabled);
	}

	// Multi-arg callbacks in multiple argument orders on the same query.
	{
		uint32_t seen = 0;
		q.each([&](const Position& p, const Acceleration& a) {
			CHECK(p.x == doctest::Approx(10.0f));
			CHECK(a.x == doctest::Approx(99.0f));
			++seen;
		});
		CHECK(seen == expectedEnabled);
	}
	{
		uint32_t seen = 0;
		q.each([&](const Acceleration& a, const Position& p) {
			CHECK(a.x == doctest::Approx(99.0f));
			CHECK(p.x == doctest::Approx(10.0f));
			++seen;
		});
		CHECK(seen == expectedEnabled);
	}
	{
		uint32_t seen = 0;
		q.each([&](const Scale& s, const Position& p, const Acceleration& a) {
			CHECK(s.x == doctest::Approx(500.0f));
			CHECK(p.x == doctest::Approx(10.0f));
			CHECK(a.x == doctest::Approx(99.0f));
			++seen;
		});
		CHECK(seen == expectedEnabled);
	}

	// Re-enabling a previously disabled entity and disabling an enabled one must refresh row ranges.
	wld.set<Position>(firstDisabled) = {10.0f, 11.0f, 12.0f};
	wld.set<Acceleration>(firstDisabled) = {99.0f, 98.0f, 97.0f};
	wld.set<Scale>(firstDisabled) = {500.0f, 501.0f, 502.0f};
	wld.enable(firstDisabled, true);
	wld.enable(firstEnabled, false);
	{
		uint32_t seen = 0;
		q.each([&](const Position& p, const Acceleration& a) {
			CHECK(p.x == doctest::Approx(10.0f));
			CHECK(a.x == doctest::Approx(99.0f));
			++seen;
		});
		CHECK(seen == expectedEnabled);
	}
}

TEST_CASE("Query - source-gated OR/ALL with NOT completes when archetype mask is disjoint") {
	struct SrcTagA {};
	struct ExcludedTagB {};
	struct OrTagC {};
	struct UnrelatedTagD {};

	auto run_case = [](bool useCached) {
		TestWorld twld;

		const auto src = wld.add();
		wld.add<SrcTagA>(src);

		const auto eEmpty = wld.add();
		const auto eB = wld.add();
		wld.add<ExcludedTagB>(eB);
		const auto eC = wld.add();
		wld.add<OrTagC>(eC);
		const auto eBC = wld.add();
		wld.add<ExcludedTagB>(eBC);
		wld.add<OrTagC>(eBC);
		const auto eD = wld.add();
		wld.add<UnrelatedTagD>(eD);
		const auto eBD = wld.add();
		wld.add<ExcludedTagB>(eBD);
		wld.add<UnrelatedTagD>(eBD);

		// Ensure at least one entity carries a tag whose bloom mask is disjoint from OrTagC and ExcludedTagB.
		const auto tagBEnt = wld.add<ExcludedTagB>().entity;
		const auto tagCEnt = wld.add<OrTagC>().entity;
		const auto maskB = ecs::build_entity_mask({&tagBEnt, 1});
		const auto maskC = ecs::build_entity_mask({&tagCEnt, 1});
		ecs::Entity disjointTag = wld.add();
		while (ecs::match_entity_mask(ecs::build_entity_mask({&disjointTag, 1}), maskB) ||
					 ecs::match_entity_mask(ecs::build_entity_mask({&disjointTag, 1}), maskC)) {
			disjointTag = wld.add();
		}
		const auto eDisjoint = wld.add();
		wld.add(eDisjoint, disjointTag);

		auto collect_seen = [&](auto& q) {
			cnt::darr<ecs::Entity> seen;
			q.each([&](ecs::Entity e) {
				seen.push_back(e);
			});
			return seen;
		};

		auto qOrSrc = useCached ? wld.query() : wld.uquery();
		qOrSrc.or_<SrcTagA>(ecs::QueryTermOptions{}.src(src)).or_<OrTagC>().no<ExcludedTagB>();

		{
			const auto seen = collect_seen(qOrSrc);
			CHECK(core::has(seen, src));
			CHECK(core::has(seen, eEmpty));
			CHECK(core::has(seen, eC));
			CHECK(core::has(seen, eD));
			CHECK(core::has(seen, eDisjoint));
			CHECK_FALSE(core::has(seen, eB));
			CHECK_FALSE(core::has(seen, eBC));
			CHECK_FALSE(core::has(seen, eBD));
			CHECK(qOrSrc.count() == seen.size());
		}

		// When source no longer satisfies SrcTagA, OR falls back to OrTagC and still excludes ExcludedTagB.
		wld.del<SrcTagA>(src);
		{
			const auto seen = collect_seen(qOrSrc);
			CHECK(core::has(seen, eC));
			CHECK_FALSE(core::has(seen, src));
			CHECK_FALSE(core::has(seen, eEmpty));
			CHECK_FALSE(core::has(seen, eB));
			CHECK_FALSE(core::has(seen, eBC));
			CHECK_FALSE(core::has(seen, eD));
			CHECK_FALSE(core::has(seen, eBD));
			CHECK_FALSE(core::has(seen, eDisjoint));
			CHECK(qOrSrc.count() == seen.size());
		}

		// Re-add SrcTagA and verify source-gated ALL with NOT as well.
		wld.add<SrcTagA>(src);
		auto qAllSrc = useCached ? wld.query() : wld.uquery();
		qAllSrc.all<SrcTagA>(ecs::QueryTermOptions{}.src(src)).no<ExcludedTagB>();
		{
			const auto seen = collect_seen(qAllSrc);
			CHECK(core::has(seen, src));
			CHECK(core::has(seen, eEmpty));
			CHECK(core::has(seen, eC));
			CHECK(core::has(seen, eD));
			CHECK(core::has(seen, eDisjoint));
			CHECK_FALSE(core::has(seen, eB));
			CHECK_FALSE(core::has(seen, eBC));
			CHECK_FALSE(core::has(seen, eBD));
			CHECK(qAllSrc.count() == seen.size());
		}
	};

	SUBCASE("Cached") {
		run_case(true);
	}
	SUBCASE("Uncached") {
		run_case(false);
	}
}

TEST_CASE("Query - NOT queries retain entities whose tags collide in bloom mask") {
	struct SrcTag {};
	struct Present {};

	auto run_case = [](bool useCached) {
		TestWorld twld;

		const auto excludedA = wld.add();
		const auto excludedB = wld.add();
		const auto maskA = ecs::build_entity_mask({&excludedA, 1});
		const auto maskB = ecs::build_entity_mask({&excludedB, 1});

		auto find_tag_with_mask = [&](ecs::QueryMask targetMask, bool wantMatch) {
			ecs::Entity found = ecs::EntityBad;
			GAIA_FOR(512) {
				const auto candidate = wld.add();
				const auto candidateMask = ecs::build_entity_mask({&candidate, 1});
				const bool matches = ecs::match_entity_mask(candidateMask, targetMask);
				if (matches == wantMatch) {
					found = candidate;
					break;
				}
				wld.del(candidate);
			}
			wld.update();
			return found;
		};

		const auto collidingWithA = find_tag_with_mask(maskA, true);
		const auto disjointFromA = find_tag_with_mask(maskA, false);
		const auto collidingWithB = find_tag_with_mask(maskB, true);
		CHECK(disjointFromA != ecs::EntityBad);
#if !GAIA_USE_PARTITIONED_BLOOM_FILTER
		CHECK(collidingWithA != ecs::EntityBad);
		CHECK(collidingWithB != ecs::EntityBad);
		CHECK(collidingWithA != excludedA);
		CHECK(collidingWithB != excludedB);
#endif
		if (disjointFromA == ecs::EntityBad)
			return;

		const auto src = wld.add();
		wld.add<SrcTag>(src);

		const auto eEmpty = wld.add();

		const auto eDisjoint = wld.add();
		wld.add(eDisjoint, disjointFromA);

		const auto eCollidingA = wld.add();
		if (collidingWithA != ecs::EntityBad)
			wld.add(eCollidingA, collidingWithA);

		const auto eCollidingB = wld.add();
		if (collidingWithB != ecs::EntityBad)
			wld.add(eCollidingB, collidingWithB);

		const auto eCollidingBoth = wld.add();
		if (collidingWithA != ecs::EntityBad)
			wld.add(eCollidingBoth, collidingWithA);
		if (collidingWithB != ecs::EntityBad)
			wld.add(eCollidingBoth, collidingWithB);

		const auto eExcludedA = wld.add();
		wld.add(eExcludedA, excludedA);

		const auto eCollidingAWithExcludedA = wld.add();
		if (collidingWithA != ecs::EntityBad)
			wld.add(eCollidingAWithExcludedA, collidingWithA);
		wld.add(eCollidingAWithExcludedA, excludedA);

		const auto eExcludedB = wld.add();
		wld.add(eExcludedB, excludedB);

		const auto ePresentColliding = wld.add();
		wld.add<Present>(ePresentColliding);
		if (collidingWithA != ecs::EntityBad)
			wld.add(ePresentColliding, collidingWithA);

		const auto ePresentExcluded = wld.add();
		wld.add<Present>(ePresentExcluded);
		if (collidingWithA != ecs::EntityBad)
			wld.add(ePresentExcluded, collidingWithA);
		wld.add(ePresentExcluded, excludedA);

		auto collect_seen = [&](auto& q) {
			cnt::darr<ecs::Entity> seen;
			q.each([&](ecs::Entity e) {
				seen.push_back(e);
			});
			return seen;
		};

		// Single pure NOT query
		auto qNoA = useCached ? wld.query() : wld.uquery();
		qNoA.no(excludedA);
		{
			const auto seen = collect_seen(qNoA);
			CHECK(core::has(seen, eEmpty));
			CHECK(core::has(seen, eDisjoint));
			CHECK(core::has(seen, eCollidingA));
			CHECK(core::has(seen, eCollidingB));
			CHECK(core::has(seen, eCollidingBoth));
			CHECK(core::has(seen, eExcludedB));
			CHECK(core::has(seen, ePresentColliding));
			CHECK_FALSE(core::has(seen, eExcludedA));
			CHECK_FALSE(core::has(seen, eCollidingAWithExcludedA));
			CHECK_FALSE(core::has(seen, ePresentExcluded));
			CHECK(qNoA.count() == seen.size());
		}

		// Multiple NOT terms
		auto qNoAB = useCached ? wld.query() : wld.uquery();
		qNoAB.no(excludedA).no(excludedB);
		{
			const auto seen = collect_seen(qNoAB);
			CHECK(core::has(seen, eEmpty));
			CHECK(core::has(seen, eDisjoint));
			CHECK(core::has(seen, eCollidingA));
			CHECK(core::has(seen, eCollidingB));
			CHECK(core::has(seen, eCollidingBoth));
			CHECK(core::has(seen, ePresentColliding));
			CHECK_FALSE(core::has(seen, eExcludedA));
			CHECK_FALSE(core::has(seen, eCollidingAWithExcludedA));
			CHECK_FALSE(core::has(seen, eExcludedB));
			CHECK_FALSE(core::has(seen, ePresentExcluded));
			CHECK(qNoAB.count() == seen.size());
		}

		// ALL + NOT query
		auto qPresentNoA = useCached ? wld.query() : wld.uquery();
		qPresentNoA.all<Present>().no(excludedA);
		{
			const auto seen = collect_seen(qPresentNoA);
			CHECK(seen.size() == 1);
			CHECK(seen[0] == ePresentColliding);
			CHECK(qPresentNoA.count() == 1);
		}

		// Source-gated ALL + NOT query
		auto qSrcNoA = useCached ? wld.query() : wld.uquery();
		qSrcNoA.all<SrcTag>(ecs::QueryTermOptions{}.src(src)).no(excludedA);
		{
			const auto seen = collect_seen(qSrcNoA);
			CHECK(core::has(seen, eEmpty));
			CHECK(core::has(seen, eDisjoint));
			CHECK(core::has(seen, eCollidingA));
			CHECK(core::has(seen, ePresentColliding));
			CHECK_FALSE(core::has(seen, eExcludedA));
			CHECK_FALSE(core::has(seen, eCollidingAWithExcludedA));
			CHECK_FALSE(core::has(seen, ePresentExcluded));
			CHECK(qSrcNoA.count() == seen.size());
		}
	};

	SUBCASE("Cached") {
		run_case(true);
	}
	SUBCASE("Uncached") {
		run_case(false);
	}
}

TEST_CASE("Query - pair wildcards do not match non-pair components on pair-bearing archetypes") {
	auto run_case = [](bool useCached) {
		TestWorld twld;

		const auto posEnt = wld.add<Position>().entity;
		const auto otherRel = wld.add();
		const auto otherTgt = wld.add();
		const auto targetEnt = wld.add();
		const auto derivedTarget = wld.add();
		wld.as(derivedTarget, targetEnt);

		// Create a recycled non-pair entity whose generation equals targetEnt.id() to exercise Pair(All, targetEnt).
		ecs::Entity recycledMatchingGen = wld.add();
		const auto targetId = targetEnt.id();
		while (recycledMatchingGen.gen() < targetId) {
			wld.del(recycledMatchingGen);
			wld.update();
			recycledMatchingGen = wld.add();
		}
		CHECK(recycledMatchingGen.gen() == targetId);
		CHECK_FALSE(recycledMatchingGen.pair());

		// Plain Position + unrelated pair: must NOT match Pair(posEnt, All).
		const auto ePosUnrelatedPair = wld.add();
		wld.add<Position>(ePosUnrelatedPair);
		wld.add(ePosUnrelatedPair, ecs::Pair(otherRel, otherTgt));

		// Plain Position + matching Pair(posEnt, otherTgt): MUST match Pair(posEnt, All).
		const auto ePosMatchingPair = wld.add();
		wld.add<Position>(ePosMatchingPair);
		wld.add(ePosMatchingPair, ecs::Pair(posEnt, otherTgt));

		// Recycled non-pair tag with gen() == targetEnt.id() + unrelated pair: must NOT match Pair(All, targetEnt).
		const auto eRecycledUnrelatedPair = wld.add();
		wld.add<Position>(eRecycledUnrelatedPair);
		wld.add(eRecycledUnrelatedPair, recycledMatchingGen);
		wld.add(eRecycledUnrelatedPair, ecs::Pair(otherRel, otherTgt));

		// Actual Pair(otherRel, targetEnt): MUST match Pair(All, targetEnt).
		const auto eMatchingTargetPair = wld.add();
		wld.add<Position>(eMatchingTargetPair);
		wld.add(eMatchingTargetPair, ecs::Pair(otherRel, targetEnt));

		// Plain Position with no pairs.
		const auto ePosOnly = wld.add();
		wld.add<Position>(ePosOnly);

		auto collect_seen = [&](auto& q) {
			cnt::darr<ecs::Entity> seen;
			q.each([&](ecs::Entity e) {
				seen.push_back(e);
			});
			return seen;
		};

		// Wildcard mode (cmp_ids_pairs): no(Pair(posEnt, All)) must keep ePosUnrelatedPair.
		{
			auto q = useCached ? wld.query() : wld.uquery();
			q.all<Position>().no(ecs::Pair(posEnt, ecs::All));
			const auto seen = collect_seen(q);
			CHECK(core::has(seen, ePosUnrelatedPair));
			CHECK(core::has(seen, eRecycledUnrelatedPair));
			CHECK(core::has(seen, eMatchingTargetPair));
			CHECK(core::has(seen, ePosOnly));
			CHECK_FALSE(core::has(seen, ePosMatchingPair));
			CHECK(q.count() == seen.size());
		}

		// Wildcard mode (cmp_ids_pairs): all(Pair(posEnt, All)) must match only ePosMatchingPair.
		{
			auto q = useCached ? wld.query() : wld.uquery();
			q.all<Position>().all(ecs::Pair(posEnt, ecs::All));
			const auto seen = collect_seen(q);
			CHECK(seen.size() == 1);
			if (seen.size() == 1)
				CHECK(seen[0] == ePosMatchingPair);
		}

		// Wildcard/Complex mode (cmp_ids_is_pairs, since targetEnt is an Is base):
		// Pair(All, targetEnt) must NOT match recycledMatchingGen on eRecycledUnrelatedPair.
		{
			auto qAllTgt = useCached ? wld.query() : wld.uquery();
			qAllTgt.all<Position>().all(ecs::Pair(ecs::All, targetEnt));
			const auto seen = collect_seen(qAllTgt);
			CHECK(seen.size() == 1);
			if (seen.size() == 1)
				CHECK(seen[0] == eMatchingTargetPair);

			auto qNoTgt = useCached ? wld.query() : wld.uquery();
			qNoTgt.all<Position>().no(ecs::Pair(ecs::All, targetEnt));
			const auto seenNo = collect_seen(qNoTgt);
			CHECK(core::has(seenNo, ePosUnrelatedPair));
			CHECK(core::has(seenNo, ePosMatchingPair));
			CHECK(core::has(seenNo, eRecycledUnrelatedPair));
			CHECK(core::has(seenNo, ePosOnly));
			CHECK_FALSE(core::has(seenNo, eMatchingTargetPair));
			CHECK(qNoTgt.count() == seenNo.size());
		}

		// Complex mode (cmp_ids_is_pairs): targetEnt has an Is-derived child so as_mask_1 != 0.
		// Pair(posEnt, All) must still ignore plain Position on pair-bearing archetypes.
		{
			const auto eComplexPlainPos = wld.add();
			wld.add<Position>(eComplexPlainPos);
			wld.add(eComplexPlainPos, ecs::Pair(otherRel, targetEnt));

			const auto eComplexPairPos = wld.add();
			wld.add<Position>(eComplexPairPos);
			wld.add(eComplexPairPos, ecs::Pair(otherRel, targetEnt));
			wld.add(eComplexPairPos, ecs::Pair(posEnt, otherTgt));

			auto qNoPosPair = useCached ? wld.query() : wld.uquery();
			qNoPosPair.all<Position>().all(ecs::Pair(otherRel, targetEnt)).no(ecs::Pair(posEnt, ecs::All));
			const auto seen = collect_seen(qNoPosPair);
			CHECK(core::has(seen, eMatchingTargetPair));
			CHECK(core::has(seen, eComplexPlainPos));
			CHECK_FALSE(core::has(seen, eComplexPairPos));
			CHECK(qNoPosPair.count() == seen.size());

			auto qAllPosPair = useCached ? wld.query() : wld.uquery();
			qAllPosPair.all<Position>().all(ecs::Pair(otherRel, targetEnt)).all(ecs::Pair(posEnt, ecs::All));
			const auto seenAll = collect_seen(qAllPosPair);
			CHECK(seenAll.size() == 1);
			if (seenAll.size() == 1)
				CHECK(seenAll[0] == eComplexPairPos);
		}
	};

	SUBCASE("Cached") {
		run_case(true);
	}
	SUBCASE("Uncached") {
		run_case(false);
	}
}

TEST_CASE("Query - Is matching traverses target entity on pairless and pair-bearing archetypes") {
	auto run_case = [](bool useCached) {
		TestWorld twld;

		const auto base = wld.add();
		const auto derived = wld.add();
		const auto leaf = wld.add();
		const auto unrelated = wld.add();
		const auto otherRel = wld.add();
		const auto otherTgt = wld.add();

		wld.as(derived, base);
		wld.as(leaf, derived);

		// Source entities in pairless archetypes (pairs() == 0, exercises cmp_ids_is via match_single_id_on_archetype).
		const auto srcBase = wld.add();
		wld.add(srcBase, base);

		const auto srcDerived = wld.add();
		wld.add(srcDerived, derived);

		const auto srcLeaf = wld.add();
		wld.add(srcLeaf, leaf);

		const auto srcUnrelated = wld.add();
		wld.add(srcUnrelated, unrelated);

		// Target entities with Position.
		const auto ePlain = wld.add();
		wld.add<Position>(ePlain);

		const auto ePairUnrelated = wld.add();
		wld.add<Position>(ePairUnrelated);
		wld.add(ePairUnrelated, ecs::Pair(otherRel, otherTgt));

		const auto ePairIsDerived = wld.add();
		wld.add<Position>(ePairIsDerived);
		wld.as(ePairIsDerived, derived);

		const auto* pArchSrcBase = ecs::world_entity_archetype(wld, srcBase);
		const auto* pArchSrcDerived = ecs::world_entity_archetype(wld, srcDerived);
		const auto* pArchSrcLeaf = ecs::world_entity_archetype(wld, srcLeaf);
		const auto* pArchSrcUnrelated = ecs::world_entity_archetype(wld, srcUnrelated);
		CHECK(pArchSrcBase != nullptr);
		CHECK(pArchSrcDerived != nullptr);
		CHECK(pArchSrcLeaf != nullptr);
		CHECK(pArchSrcUnrelated != nullptr);
		if (pArchSrcBase != nullptr && pArchSrcDerived != nullptr && pArchSrcLeaf != nullptr &&
				pArchSrcUnrelated != nullptr) {
			CHECK(pArchSrcBase->pairs() == 0);
			CHECK(pArchSrcDerived->pairs() == 0);
			CHECK(pArchSrcLeaf->pairs() == 0);
			CHECK(pArchSrcUnrelated->pairs() == 0);

			const ecs::Entity isBase = ecs::Pair(ecs::Is, base);
			const ecs::Entity isAny = ecs::Pair(ecs::Is, ecs::All);
			CHECK(ecs::vm::detail::match_single_id_on_archetype(wld, *pArchSrcBase, isBase));
			CHECK(ecs::vm::detail::match_single_id_on_archetype(wld, *pArchSrcDerived, isBase));
			CHECK(ecs::vm::detail::match_single_id_on_archetype(wld, *pArchSrcLeaf, isBase));
			CHECK_FALSE(ecs::vm::detail::match_single_id_on_archetype(wld, *pArchSrcUnrelated, isBase));
			CHECK_FALSE(ecs::vm::detail::match_single_id_on_archetype(wld, *pArchSrcBase, isAny));
			CHECK_FALSE(ecs::vm::detail::match_single_id_on_archetype(wld, *pArchSrcDerived, isAny));
		}

		auto collect_seen = [&](auto& q) {
			cnt::darr<ecs::Entity> seen;
			q.each([&](ecs::Entity e) {
				seen.push_back(e);
			});
			return seen;
		};

		// Source-gated Pair(Is, base) against pairless source archetypes must traverse base -> derived -> leaf.
		{
			auto qSrcBase = useCached ? wld.query() : wld.uquery();
			qSrcBase.all<Position>().all(ecs::Pair(ecs::Is, base), ecs::QueryTermOptions{}.src(srcBase));
			CHECK(qSrcBase.count() == 3);

			auto qSrcDerived = useCached ? wld.query() : wld.uquery();
			qSrcDerived.all<Position>().all(ecs::Pair(ecs::Is, base), ecs::QueryTermOptions{}.src(srcDerived));
			CHECK(qSrcDerived.count() == 3);

			auto qSrcLeaf = useCached ? wld.query() : wld.uquery();
			qSrcLeaf.all<Position>().all(ecs::Pair(ecs::Is, base), ecs::QueryTermOptions{}.src(srcLeaf));
			CHECK(qSrcLeaf.count() == 3);

			auto qSrcUnrelated = useCached ? wld.query() : wld.uquery();
			qSrcUnrelated.all<Position>().all(ecs::Pair(ecs::Is, base), ecs::QueryTermOptions{}.src(srcUnrelated));
			CHECK(qSrcUnrelated.count() == 0);
		}

		// Pair(Is, base) with ALL<Position> on entity with (Is, derived).
		{
			auto qAll = useCached ? wld.query() : wld.uquery();
			qAll.all<Position>().all(ecs::Pair(ecs::Is, base));
			const auto seen = collect_seen(qAll);
			CHECK(seen.size() == 1);
			if (seen.size() == 1)
				CHECK(seen[0] == ePairIsDerived);
		}

		// Pair(Is, All) must match only entities carrying an (Is, *) pair (not pairless or unrelated-pair archetypes).
		{
			auto qIsAny = useCached ? wld.query() : wld.uquery();
			qIsAny.all<Position>().all(ecs::Pair(ecs::Is, ecs::All));
			const auto seen = collect_seen(qIsAny);
			CHECK(seen.size() == 1);
			if (seen.size() == 1)
				CHECK(seen[0] == ePairIsDerived);

			auto qNoIsAny = useCached ? wld.query() : wld.uquery();
			qNoIsAny.all<Position>().no(ecs::Pair(ecs::Is, ecs::All));
			const auto seenNo = collect_seen(qNoIsAny);
			CHECK(core::has(seenNo, ePlain));
			CHECK(core::has(seenNo, ePairUnrelated));
			CHECK_FALSE(core::has(seenNo, ePairIsDerived));
			CHECK(qNoIsAny.count() == seenNo.size());
		}
	};

	SUBCASE("Cached") {
		run_case(true);
	}
	SUBCASE("Uncached") {
		run_case(false);
	}
}
