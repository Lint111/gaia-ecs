//! Rejection must be observable in optimized and unoptimized builds without aborting.
#undef GAIA_DISABLE_ASSERTS
#define GAIA_DISABLE_ASSERTS 1
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "test_common.h"

namespace {
	//! Checks the boundary independently of selector guards and of returned results.
	template <typename Func>
	void rejects_at_entry(Func func) {
		ecs::Query::TestPrepareQueryCalls = 0;
		ecs::Query::TestQuerySelectorCalls = 0;
		func();
		CHECK(ecs::Query::TestPrepareQueryCalls == 1);
		CHECK(ecs::Query::TestQuerySelectorCalls == 0);
	}
}

TEST_CASE("Query - validity funnel precedes every selector") {
	for (const bool cached: {false, true}) {
		for (uint32_t shape = 0; shape < 3; ++shape) {
			CAPTURE(cached);
			CAPTURE(shape);
			TestWorld twld;
			const auto entity = wld.add();
			const auto base = wld.add();
			const auto relation = wld.add();
			wld.add(relation, ecs::Exclusive);
			wld.add(relation, ecs::DontFragment);
			auto query = cached ? wld.query() : wld.uquery();
			auto control = cached ? wld.query() : wld.uquery();
			if (shape == 1) {
				wld.add(entity, ecs::Pair(relation, base));
				query.all(ecs::Pair(relation, base));
				control.all(ecs::Pair(relation, base));
			} else if (shape == 2) {
				wld.add(entity, ecs::Pair(ecs::Is, base));
				query.in(base);
				control.in(base);
			}
			for (uint32_t i = shape == 0 ? 0U : 1U; i < ecs::MAX_ITEMS_IN_QUERY; ++i) {
				const auto term = wld.add();
				wld.add(entity, term);
				query.all(term);
				control.all(term);
			}
			CHECK(control.valid());
			CHECK(control.count() == 1);
			query.all(wld.add());
			CHECK_FALSE(query.valid());
			uint32_t visited = 0;
			auto typed = [&]() { ++visited; };
			auto iter = [&](ecs::Iter& it) { visited += it.size(); };
			rejects_at_entry([&]() { CHECK(query.count() == 0); });
			rejects_at_entry([&]() { CHECK(query.empty()); });
			for (const auto mode: {ecs::QueryExecType::Default, ecs::QueryExecType::Parallel,
					 ecs::QueryExecType::ParallelPerf, ecs::QueryExecType::ParallelEff}) {
				CAPTURE(mode);
				rejects_at_entry([&]() { query.each(typed, mode); });
				rejects_at_entry([&]() { query.each(iter, mode); });
				rejects_at_entry([&]() {
					auto job = query.job(iter, mode);
					job.submit();
					job.wait();
				});
				rejects_at_entry([&]() {
					auto job = query.job(typed, mode);
					job.submit();
					job.wait();
				});
				rejects_at_entry([&]() {
					ecs::QueryJobStatus status = ecs::QueryJobStatus::Ready;
					auto job = query.job(typed, mode, &status);
					CHECK_FALSE(job.valid());
					CHECK(status == ecs::QueryJobStatus::Rejected);
				});
				ecs::TypedQueryExecState state{};
				ecs::Query::TypedQueryErasedOps ops{};
				rejects_at_entry([&]() { query.each_typed_erased(mode, &visited, state, ops); });
				rejects_at_entry([&]() { query.each_iter_erased(mode, &visited, state, nullptr, nullptr); });
			}
			rejects_at_entry([&]() {
				query.each_entity_enabled(&visited, [](void* ctx, ecs::Entity) { ++*static_cast<uint32_t*>(ctx); });
			});
			cnt::darray<ecs::Entity> entities;
			rejects_at_entry([&]() { query.collect_entities_enabled(entities); });
			rejects_at_entry([&]() { query.arr(entities); });
			CHECK(entities.empty());
			rejects_at_entry([&]() { query.each_arch([&](ecs::Iter&) { ++visited; }); });
			rejects_at_entry([&]() { query.each_walk(iter, relation); });
			rejects_at_entry([&]() { query.each_walk(typed, relation); });
			cnt::darray<ecs::GroupId> groups;
			rejects_at_entry([&]() { query.groups(groups, true); });
			CHECK(groups.empty());
			ecs::QueryWork work;
			rejects_at_entry([&]() { CHECK(work.prepare(query) == ecs::QueryJobStatus::Rejected); });
			CHECK(work.empty());
			auto& info = query.fetch();
			const auto& ec = ecs::fetch(wld, entity);
			rejects_at_entry([&]() { CHECK_FALSE(query.matches_any(info, *ec.pArchetype, {&entity, 1})); });
			rejects_at_entry([&]() { CHECK_FALSE(query.match_one(info, *ec.pArchetype, {&entity, 1})); });
			rejects_at_entry([&]() { query.match_all(info); });
			CHECK(info.cache_archetype_view().empty());
			rejects_at_entry([&]() { query.diag(); });
			rejects_at_entry([&]() {
				CHECK(query.test_iter_plan().mode == ecs::Query::QueryPlanMode::Empty);
			});
			rejects_at_entry([&]() {
				CHECK(query.test_typed_plan(typed).mode == ecs::Query::QueryPlanMode::Empty);
			});
			control.each([&](ecs::Iter& it) {
				rejects_at_entry([&]() { query.each_iter(it, typed); });
				ecs::TypedQueryExecState state{};
				rejects_at_entry([&]() { query.each_iter_erased(it, &visited, state, nullptr, nullptr); });
			});
			CHECK(visited == 0);
		}
	}
}

TEST_CASE("Query - valid empty query reports Empty, not Rejected") {
	TestWorld twld;
	auto query = wld.query();
	query.all(wld.add());
	CHECK(query.valid());
	auto typed = []() {};
	ecs::QueryJobStatus status = ecs::QueryJobStatus::Ready;
	auto job = query.job(typed, ecs::QueryExecType::Default, &status);
	CHECK_FALSE(job.valid());
	CHECK(status == ecs::QueryJobStatus::Empty);
	ecs::QueryWork work;
	CHECK(work.prepare(query) == ecs::QueryJobStatus::Empty);
}

TEST_CASE("Observer - validity funnel rejects over-capacity seed shapes") {
	for (uint32_t shape = 0; shape < 3; ++shape) {
		CAPTURE(shape);
		TestWorld twld;
		const auto base = wld.add();
		const auto relation = wld.add();
		wld.add(relation, ecs::Exclusive);
		wld.add(relation, ecs::DontFragment);
		ecs::Entity terms[ecs::MAX_ITEMS_IN_QUERY + 1];
		GAIA_FOR(ecs::MAX_ITEMS_IN_QUERY + 1) terms[i] = wld.add();
		if (shape == 1)
			terms[0] = ecs::Pair(relation, base);
		else if (shape == 2)
			terms[0] = ecs::Pair(ecs::Is, base);
		uint32_t visited = 0;
		auto builder = wld.observer().event(ecs::ObserverEvent::OnAdd);
		GAIA_FOR(ecs::MAX_ITEMS_IN_QUERY + 1) builder.all(terms[i]);
		builder.on_each([&](ecs::Iter& it) { visited += it.size(); });
		const auto entity = wld.add();
		GAIA_FOR(ecs::MAX_ITEMS_IN_QUERY) wld.add(entity, terms[i]);
		CHECK(visited == 0);
		wld.add(entity, terms[ecs::MAX_ITEMS_IN_QUERY]);
		CHECK(visited == 0);
	}
}
