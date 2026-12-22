#include "test_common.h"
#include <thread>

namespace {

	//! Marker type used by tests to request World::uquery().
	struct QueryUncached {};
} // namespace

TEST_CASE("Query Filter - changed pair query survives target deletion and recycling") {
	TestWorld twld;
	struct Marker {};

	const auto relation = wld.add();
	const auto target = wld.add();
	const auto source = wld.add();
	const auto pair = ecs::Pair(relation, target);
	wld.add<Marker>(source);
	wld.add(source, pair);

	auto query = wld.query().all<Marker>().all(pair).changed(pair);
	expect_changed_consume_exact(query, {source});

	wld.del(target);
	wld.update();
	CHECK(wld.has(source));
	CHECK_FALSE(wld.has(source, pair));
	expect_changed_consume_exact(query, {});

	const auto recycledTarget = wld.add();
	CHECK(recycledTarget.id() == target.id());
	CHECK(recycledTarget.gen() != target.gen());
	wld.add(source, ecs::Pair(relation, recycledTarget));

	expect_changed_consume_exact(query, {source});
}

TEST_CASE("Query Filter - Iter direct mutable views track changes correctly") {
	SUBCASE("AoS") {
		TestWorld twld;

		auto e = wld.add();
		wld.add<Position>(e, {1, 2, 3});

		ecs::Query qChanged = wld.query().all<Position>().changed<Position>();
		ecs::Query qMut = wld.query().all<Position&>();

		uint32_t cnt = 0;
		qChanged.each([&]([[maybe_unused]] const Position& p) {
			++cnt;
		});
		CHECK(cnt == 1);

		cnt = 0;
		qChanged.each([&]([[maybe_unused]] const Position& p) {
			++cnt;
		});
		CHECK(cnt == 0);

		qMut.each([&](ecs::Iter& it) {
			auto posView = it.sview_mut<Position>(0);
			GAIA_EACH(it) {
				posView[i].x += 10.0f;
			}
		});

		cnt = 0;
		qChanged.each([&]([[maybe_unused]] const Position& p) {
			++cnt;
		});
		CHECK(cnt == 0);

		qMut.each([&](ecs::Iter& it) {
			auto posView = it.view_mut<Position>(0);
			GAIA_EACH(it) {
				posView[i].y += 20.0f;
			}
		});

		cnt = 0;
		qChanged.each([&]([[maybe_unused]] const Position& p) {
			++cnt;
		});
		CHECK(cnt == 1);
	}

	SUBCASE("SoA") {
		TestWorld twld;

		auto e = wld.add();
		wld.add<PositionSoA>(e, {1, 2, 3});

		ecs::Query qChanged = wld.query().all<PositionSoA>().changed<PositionSoA>();
		ecs::Query qMut = wld.query().all<PositionSoA&>();

		uint32_t cnt = 0;
		qChanged.each([&]([[maybe_unused]] const PositionSoA& p) {
			++cnt;
		});
		CHECK(cnt == 1);

		cnt = 0;
		qChanged.each([&]([[maybe_unused]] const PositionSoA& p) {
			++cnt;
		});
		CHECK(cnt == 0);

		qMut.each([&](ecs::Iter& it) {
			auto posView = it.sview_mut<PositionSoA>(0);
			auto xs = posView.template set<0>();
			GAIA_EACH(it) {
				xs[i] += 10.0f;
			}
		});

		cnt = 0;
		qChanged.each([&]([[maybe_unused]] const PositionSoA& p) {
			++cnt;
		});
		CHECK(cnt == 0);

		qMut.each([&](ecs::Iter& it) {
			auto posView = it.view_mut<PositionSoA>(0);
			auto ys = posView.template set<1>();
			GAIA_EACH(it) {
				ys[i] += 20.0f;
			}
		});

		cnt = 0;
		qChanged.each([&]([[maybe_unused]] const PositionSoA& p) {
			++cnt;
		});
		CHECK(cnt == 1);
	}
}

TEST_CASE("Query Filter - Iter auto mutable views track changes correctly") {
	SUBCASE("AoS") {
		TestWorld twld;

		auto e = wld.add();
		wld.add<Position>(e, {1, 2, 3});

		ecs::Query qChanged = wld.query().all<Position>().changed<Position>();
		ecs::Query qMut = wld.query().all<Position&>();

		uint32_t cnt = 0;
		qChanged.each([&]([[maybe_unused]] const Position& p) {
			++cnt;
		});
		CHECK(cnt == 1);

		cnt = 0;
		qChanged.each([&]([[maybe_unused]] const Position& p) {
			++cnt;
		});
		CHECK(cnt == 0);

		qMut.each([&](ecs::Iter& it) {
			auto posView = it.sview_auto_any<Position&>();
			auto posViewDirect = it.sview_auto<Position&>();
			GAIA_EACH(it) {
				posView[i].x += 10.0f;
				posViewDirect[i].y += 10.0f;
			}
		});

		cnt = 0;
		qChanged.each([&]([[maybe_unused]] const Position& p) {
			++cnt;
		});
		CHECK(cnt == 0);

		qMut.each([&](ecs::Iter& it) {
			auto posView = it.view_auto_any<Position&>();
			auto posViewDirect = it.view_auto<Position&>();
			GAIA_EACH(it) {
				posView[i].x += 20.0f;
				posViewDirect[i].y += 20.0f;
			}
		});

		cnt = 0;
		qChanged.each([&]([[maybe_unused]] const Position& p) {
			++cnt;
		});
		CHECK(cnt == 1);
	}

	SUBCASE("SoA") {
		TestWorld twld;

		auto e = wld.add();
		wld.add<PositionSoA>(e, {1, 2, 3});

		ecs::Query qChanged = wld.query().all<PositionSoA>().changed<PositionSoA>();
		ecs::Query qMut = wld.query().all<PositionSoA&>();

		uint32_t cnt = 0;
		qChanged.each([&]([[maybe_unused]] const PositionSoA& p) {
			++cnt;
		});
		CHECK(cnt == 1);

		cnt = 0;
		qChanged.each([&]([[maybe_unused]] const PositionSoA& p) {
			++cnt;
		});
		CHECK(cnt == 0);

		qMut.each([&](ecs::Iter& it) {
			auto posView = it.sview_auto_any<PositionSoA&>();
			auto posViewDirect = it.sview_auto<PositionSoA&>();
			auto xs = posView.template set<0>();
			auto ys = posViewDirect.template set<1>();
			GAIA_EACH(it) {
				xs[i] += 10.0f;
				ys[i] += 10.0f;
			}
		});

		cnt = 0;
		qChanged.each([&]([[maybe_unused]] const PositionSoA& p) {
			++cnt;
		});
		CHECK(cnt == 0);

		qMut.each([&](ecs::Iter& it) {
			auto posView = it.view_auto_any<PositionSoA&>();
			auto posViewDirect = it.view_auto<PositionSoA&>();
			auto xs = posView.template set<0>();
			auto ys = posViewDirect.template set<1>();
			GAIA_EACH(it) {
				xs[i] += 20.0f;
				ys[i] += 20.0f;
			}
		});

		cnt = 0;
		qChanged.each([&]([[maybe_unused]] const PositionSoA& p) {
			++cnt;
		});
		CHECK(cnt == 1);
	}
}

template <typename TQuery>
void Test_Query_Filter_Changed_Order_NoSystems() {
	constexpr bool UseCachedQuery = use_cached_query_v<TQuery>;

	TestWorld twld;
	struct Marker {};
	struct A {
		int value;
	};
	struct B {
		int value;
	};

	const auto e = wld.add();
	wld.add<Marker>(e);
	wld.add<A>(e, {1});
	wld.add<B>(e, {2});

	// Intentionally reversed relative to canonical component order.
	auto q = make_query<UseCachedQuery>(wld) //
							 .template all<Marker>()
							 .template all<A>()
							 .template all<B>()
							 .template changed<B>()
							 .template changed<A>();

	CHECK(q.count() == 1);
	expect_exact_entities(q, {e});

	// No writes between runs.
	CHECK(q.count() == 0);
	expect_exact_entities(q, {});

	wld.set<A>(e) = {3};
	CHECK(q.count() == 1);
	expect_exact_entities(q, {e});

	CHECK(q.count() == 0);
	expect_exact_entities(q, {});

	wld.set<B>(e) = {4};
	CHECK(q.count() == 1);
	expect_exact_entities(q, {e});
}

TEST_CASE("Query Filter - changed order no systems") {
	SUBCASE("Cached query") {
		Test_Query_Filter_Changed_Order_NoSystems<ecs::Query>();
	}
	SUBCASE("Non-cached query") {
		Test_Query_Filter_Changed_Order_NoSystems<QueryUncached>();
	}
}

template <typename TQuery>
void Test_Query_Filter_Changed_Or_Missing_Component() {
	constexpr bool UseCachedQuery = use_cached_query_v<TQuery>;

	TestWorld twld;
	struct Marker {};
	struct A {
		int value;
	};
	struct B {
		int value;
	};
	const auto compA = wld.add<A>().entity;
	const auto compB = wld.add<B>().entity;

	const auto eA = wld.add();
	wld.add<Marker>(eA);
	wld.add<A>(eA, {1});

	const auto eB = wld.add();
	wld.add<Marker>(eB);
	wld.add<B>(eB, {2});

	// Archetypes can match with only one of OR terms present.
	// Both changed filters must remain safe.
	auto q = make_query<UseCachedQuery>(wld)
							 .template all<Marker>()
							 .template or_<A>()
							 .template or_<B>()
							 .template changed<B>()
							 .template changed<A>();
	{
		auto& info = q.fetch();
		q.match_all(info);

		uint8_t fieldA = 0xFF;
		uint8_t fieldB = 0xFF;
		for (const auto& term: info.ctx().data.terms_view()) {
			if (term.id == compA)
				fieldA = term.fieldIndex;
			else if (term.id == compB)
				fieldB = term.fieldIndex;
		}
		CHECK(fieldA != 0xFF);
		CHECK(fieldB != 0xFF);

		bool sawAOnly = false;
		bool sawBOnly = false;
		const auto archetypes = info.cache_archetype_view();
		const auto cnt = (uint32_t)archetypes.size();
		GAIA_FOR(cnt) {
			const auto* pArchetype = archetypes[i];
			const bool hasA = pArchetype->has(compA);
			const bool hasB = pArchetype->has(compB);
			if (hasA == hasB)
				continue;

			const auto indices = info.indices_mapping_view(i);
			if (hasA) {
				sawAOnly = true;
				CHECK(indices[fieldA] != 0xFF);
				CHECK(indices[fieldB] == 0xFF);
			} else {
				sawBOnly = true;
				CHECK(indices[fieldA] == 0xFF);
				CHECK(indices[fieldB] != 0xFF);
			}
		}
		CHECK(sawAOnly);
		CHECK(sawBOnly);
	}

	CHECK(q.count() == 2);
	expect_exact_entities(q, {eA, eB});

	CHECK(q.count() == 0);
	expect_exact_entities(q, {});

	wld.set<A>(eA) = {3};
	CHECK(q.count() == 1);
	expect_exact_entities(q, {eA});

	wld.set<B>(eB) = {4};
	CHECK(q.count() == 1);
	expect_exact_entities(q, {eB});
}

TEST_CASE("Query Filter - changed OR terms") {
	SUBCASE("Cached query") {
		Test_Query_Filter_Changed_Or_Missing_Component<ecs::Query>();
	}
	SUBCASE("Non-cached query") {
		Test_Query_Filter_Changed_Or_Missing_Component<QueryUncached>();
	}
}

TEST_CASE("Query Filter - changed order cache keys") {
	TestWorld twld;
	struct Marker {};
	struct A {
		int value;
	};
	struct B {
		int value;
	};

	const auto e = wld.add();
	wld.add<Marker>(e);
	wld.add<A>(e, {1});
	wld.add<B>(e, {2});

	ecs::Query qAB = wld.query() //
											 .scope(ecs::QueryCacheScope::Shared)
											 .template all<Marker>()
											 .template all<A>()
											 .template all<B>()
											 .template changed<A>()
											 .template changed<B>();
	ecs::Query qBA = wld.query() //
											 .scope(ecs::QueryCacheScope::Shared)
											 .template all<Marker>()
											 .template all<A>()
											 .template all<B>()
											 .template changed<B>()
											 .template changed<A>();

	CHECK(qAB.count() == 1);
	CHECK(qBA.count() == 1);
	CHECK(qAB.id() == qBA.id());
	CHECK(qAB.gen() == qBA.gen());
}
namespace {
	struct ChangedTermA {
		float value;
	};
	struct ChangedTermB {
		float value;
	};
	struct ChangedTermC {
		float value;
	};
} // namespace

//! Runs a cached changed<ChangedTermC>() query whose terms are declared as T0, T1, T2 and checks that every
//! external write to ChangedTermC makes all rows visible again. The declared term order differs from the
//! canonical (sorted) term order, so this covers the mapping from the changed filter to the query field index.
//! \tparam T0 First declared term.
//! \tparam T1 Second declared term.
//! \tparam T2 Third declared term.
//! \param execType Query execution type used for the changed query.
template <typename T0, typename T1, typename T2>
void Test_Query_Filter_Changed_Term_Position(ecs::QueryExecType execType) {
	TestWorld twld;
	(void)wld.add<ChangedTermA>();
	(void)wld.add<ChangedTermB>();
	(void)wld.add<ChangedTermC>();

	constexpr uint32_t N = 100;
	GAIA_FOR(N) {
		const auto e = wld.add();
		wld.add<ChangedTermA>(e, {1.0f});
		wld.add<ChangedTermB>(e, {2.0f});
		wld.add<ChangedTermC>(e, {(float)i});
	}

	ecs::Query q = wld.query().template all<T0>().template all<T1>().template all<T2>().template changed<ChangedTermC>();
	ecs::Query qWriteC = wld.query().all<ChangedTermC&>();

	auto visited = [&]() {
		std::atomic_uint32_t rows = 0;
		q.each(
				[&](ecs::Iter& it) {
					rows.fetch_add(it.size(), std::memory_order_relaxed);
				},
				execType);
		return rows.load();
	};

	// The first run sees every row as changed.
	CHECK(visited() == N);

	for (uint32_t tick = 0; tick < 4; ++tick) {
		qWriteC.each([](ecs::Iter& it) {
			auto view = it.view_mut<ChangedTermC>(0);
			GAIA_EACH(it) view[i].value += 1.0f;
		});
		CHECK(visited() == N);
	}
}

TEST_CASE("Query Filter - changed term position does not depend on declared term order") {
	const ecs::QueryExecType execTypes[] = {ecs::QueryExecType::Default, ecs::QueryExecType::Parallel};
	for (const auto execType: execTypes) {
		// Read access to the changed component at declared positions 0, 1 and 2.
		Test_Query_Filter_Changed_Term_Position<const ChangedTermC, const ChangedTermA, ChangedTermB&>(execType);
		Test_Query_Filter_Changed_Term_Position<const ChangedTermA, const ChangedTermC, ChangedTermB&>(execType);
		Test_Query_Filter_Changed_Term_Position<const ChangedTermA, ChangedTermB&, const ChangedTermC>(execType);
		Test_Query_Filter_Changed_Term_Position<ChangedTermB&, const ChangedTermC, const ChangedTermA>(execType);
		// Write access to the changed component at declared positions 0, 1 and 2.
		Test_Query_Filter_Changed_Term_Position<ChangedTermC&, const ChangedTermA, const ChangedTermB>(execType);
		Test_Query_Filter_Changed_Term_Position<const ChangedTermA, ChangedTermC&, const ChangedTermB>(execType);
		Test_Query_Filter_Changed_Term_Position<const ChangedTermA, const ChangedTermB, ChangedTermC&>(execType);
		Test_Query_Filter_Changed_Term_Position<const ChangedTermB, ChangedTermC&, const ChangedTermA>(execType);
	}
}

TEST_CASE("Query Filter - cached changed queries with instance-local reporting state") {
	TestWorld twld;
	struct Marker {};
	struct A {
		int value;
	};

	const auto e = wld.add();
	wld.add<Marker>(e);
	wld.add<A>(e, {1});

	ecs::Query q0 = wld.query().template all<Marker>().template all<A>().template changed<A>();
	ecs::Query q1 = wld.query().template all<Marker>().template all<A>().template changed<A>();

	CHECK(q0.id() == q1.id());
	CHECK(q0.gen() == q1.gen());

	expect_changed_probe_state(q0, 1);
	expect_changed_consume_exact(q0, {e});
	expect_changed_probe_state(q1, 1);
	expect_changed_consume_exact(q1, {e});

	wld.set<A>(e) = {2};

	expect_changed_probe_state(q0, 1);
	expect_changed_consume_exact(q0, {e});
	expect_changed_probe_state(q1, 1);
	expect_changed_consume_exact(q1, {e});
}

TEST_CASE("Query Filter - cached changed query count is non-consuming and instance-local") {
	TestWorld twld;
	struct Marker {};
	struct A {
		int value;
	};

	const auto e = wld.add();
	wld.add<Marker>(e);
	wld.add<A>(e, {1});

	ecs::Query q0 = wld.query().template all<Marker>().template all<A>().template changed<A>();
	ecs::Query q1 = wld.query().template all<Marker>().template all<A>().template changed<A>();

	CHECK(q0.id() == q1.id());
	CHECK(q0.gen() == q1.gen());

	expect_changed_probe_state(q0, 1);
	expect_changed_probe_state(q1, 1);

	expect_changed_consume_exact(q0, {e});
	expect_changed_probe_state(q1, 1);

	expect_changed_consume_exact(q1, {e});
}

TEST_CASE("Query Filter - cached changed query empty is non-consuming and instance-local") {
	TestWorld twld;
	struct Marker {};
	struct A {
		int value;
	};

	const auto e = wld.add();
	wld.add<Marker>(e);
	wld.add<A>(e, {1});

	ecs::Query q0 = wld.query().template all<Marker>().template all<A>().template changed<A>();
	ecs::Query q1 = wld.query().template all<Marker>().template all<A>().template changed<A>();

	CHECK(q0.id() == q1.id());
	CHECK(q0.gen() == q1.gen());

	expect_changed_probe_state(q0, 1);
	expect_changed_probe_state(q1, 1);

	expect_changed_consume_exact(q0, {e});
	expect_changed_probe_state(q1, 1);

	expect_changed_consume_exact(q1, {e});
}

TEST_CASE("Query Filter - cached changed queries with instance-local var bindings") {
	TestWorld twld;
	struct Ship {};
	struct Planet {};
	struct Status {
		int value;
	};

	const auto dockedTo = wld.add();
	const auto earth = wld.add();
	const auto mars = wld.add();
	wld.add<Planet>(earth);
	wld.add<Planet>(mars);

	const auto shipEarth = wld.add();
	wld.add<Ship>(shipEarth);
	wld.add<Status>(shipEarth, {1});
	wld.add(shipEarth, ecs::Pair(dockedTo, earth));

	const auto shipMars = wld.add();
	wld.add<Ship>(shipMars);
	wld.add<Status>(shipMars, {2});
	wld.add(shipMars, ecs::Pair(dockedTo, mars));

	auto makeQuery = [&twld, dockedTo] {
		return wld.query()
				.template all<Ship>()
				.template all<Status>()
				.all(ecs::Pair(dockedTo, ecs::Var0))
				.template all<Planet>(ecs::QueryTermOptions{}.src(ecs::Var0))
				.template changed<Status>();
	};

	auto qEarth = makeQuery();
	auto qMars = makeQuery();

	qEarth.set_var(ecs::Var0, earth);
	qMars.set_var(ecs::Var0, mars);

	CHECK(qEarth.id() == qMars.id());
	CHECK(qEarth.gen() == qMars.gen());

	expect_changed_probe_state(qEarth, 1);
	expect_changed_consume_exact(qEarth, {shipEarth});
	expect_changed_probe_state(qMars, 1);
	expect_changed_consume_exact(qMars, {shipMars});

	wld.set<Status>(shipEarth) = {3};

	expect_changed_probe_state(qEarth, 1);
	expect_changed_consume_exact(qEarth, {shipEarth});
	expect_changed_probe_state(qMars, 0);
	expect_changed_consume_exact(qMars, {});

	wld.set<Status>(shipMars) = {4};

	expect_changed_probe_state(qEarth, 0);
	expect_changed_consume_exact(qEarth, {});
	expect_changed_probe_state(qMars, 1);
	expect_changed_consume_exact(qMars, {shipMars});
}

TEST_CASE("Query Filter - cached changed queries with instance-local group filters") {
	TestWorld twld;
	struct Position {
		float x, y, z;
	};

	const auto eats = wld.add();
	const auto carrot = wld.add();
	const auto salad = wld.add();

	const auto eCarrotA = wld.add();
	wld.add<Position>(eCarrotA, {1, 0, 0});
	wld.add(eCarrotA, ecs::Pair(eats, carrot));

	const auto eCarrotB = wld.add();
	wld.add<Position>(eCarrotB, {2, 0, 0});
	wld.add(eCarrotB, ecs::Pair(eats, carrot));

	const auto eSaladA = wld.add();
	wld.add<Position>(eSaladA, {3, 0, 0});
	wld.add(eSaladA, ecs::Pair(eats, salad));

	const auto eSaladB = wld.add();
	wld.add<Position>(eSaladB, {4, 0, 0});
	wld.add(eSaladB, ecs::Pair(eats, salad));

	auto qCarrot = wld.query().all<Position>().group_by(eats).changed<Position>();
	auto qSalad = wld.query().all<Position>().group_by(eats).changed<Position>();

	qCarrot.group_id(carrot);
	qSalad.group_id(salad);

	CHECK(qCarrot.id() == qSalad.id());
	CHECK(qCarrot.gen() == qSalad.gen());

	expect_changed_probe_state(qCarrot, 2);
	expect_changed_consume_exact(qCarrot, {eCarrotA, eCarrotB});
	expect_changed_probe_state(qSalad, 2);
	expect_changed_consume_exact(qSalad, {eSaladA, eSaladB});

	wld.set<Position>(eCarrotA) = {10, 0, 0};

	expect_changed_probe_state(qCarrot, 2);
	expect_changed_consume_exact(qCarrot, {eCarrotA, eCarrotB});
	expect_changed_probe_state(qSalad, 0);
	expect_changed_consume_exact(qSalad, {});

	wld.set<Position>(eSaladB) = {20, 0, 0};

	expect_changed_probe_state(qCarrot, 0);
	expect_changed_consume_exact(qCarrot, {});
	expect_changed_probe_state(qSalad, 2);
	expect_changed_consume_exact(qSalad, {eSaladA, eSaladB});
}

TEST_CASE("Query Filter - cached changed traversed source queries with instance-local var bindings") {
	TestWorld twld;
	struct Status {
		int value;
	};

	const auto rootEarth = wld.add();
	const auto rootMars = wld.add();
	wld.add<Acceleration>(rootEarth);
	wld.add<Acceleration>(rootMars);

	const auto parentEarth = wld.add();
	const auto parentMars = wld.add();
	wld.child(parentEarth, rootEarth);
	wld.child(parentMars, rootMars);

	const auto childEarth = wld.add();
	const auto childMars = wld.add();
	wld.add<Status>(childEarth, {1});
	wld.add<Status>(childMars, {2});
	wld.child(childEarth, parentEarth);
	wld.child(childMars, parentMars);

	auto makeQuery = [&] {
		return wld.query()
				.template all<Status>()
				.all(ecs::Pair(ecs::ChildOf, ecs::Var0))
				.template all<Acceleration>(ecs::QueryTermOptions{}.src(ecs::Var0).trav())
				.template changed<Status>();
	};

	auto qEarth = makeQuery();
	auto qMars = makeQuery();

	qEarth.set_var(ecs::Var0, parentEarth);
	qMars.set_var(ecs::Var0, parentMars);

	CHECK(qEarth.id() == qMars.id());
	CHECK(qEarth.gen() == qMars.gen());

	expect_changed_probe_state(qEarth, 1);
	expect_changed_consume_exact(qEarth, {childEarth});
	expect_changed_probe_state(qMars, 1);
	expect_changed_consume_exact(qMars, {childMars});

	wld.set<Status>(childEarth) = {3};

	expect_changed_probe_state(qEarth, 1);
	expect_changed_consume_exact(qEarth, {childEarth});
	expect_changed_probe_state(qMars, 0);
	expect_changed_consume_exact(qMars, {});

	wld.set<Status>(childMars) = {4};

	expect_changed_probe_state(qEarth, 0);
	expect_changed_consume_exact(qEarth, {});
	expect_changed_probe_state(qMars, 1);
	expect_changed_consume_exact(qMars, {childMars});
}

TEST_CASE("Query Filter - cached changed Parent traversed source queries report changed chunks") {
	TestWorld twld;
	struct Status {
		int value;
	};

	const auto rootEarth = wld.add();
	const auto rootMars = wld.add();
	wld.add<Acceleration>(rootEarth);
	wld.add<Acceleration>(rootMars);

	const auto parentEarth = wld.add();
	const auto parentMars = wld.add();
	wld.parent(parentEarth, rootEarth);
	wld.parent(parentMars, rootMars);

	const auto childEarth = wld.add();
	const auto childMars = wld.add();
	wld.add<Status>(childEarth, {1});
	wld.add<Status>(childMars, {2});
	wld.parent(childEarth, parentEarth);
	wld.parent(childMars, parentMars);

	auto makeQuery = [&](ecs::Entity parent) {
		return wld.query()
				.template all<Status>()
				.all(ecs::Pair(ecs::Parent, parent))
				.template all<Acceleration>(ecs::QueryTermOptions{}.src(parent).trav(ecs::Parent))
				.template changed<Status>();
	};

	auto qEarth = makeQuery(parentEarth);
	auto qMars = makeQuery(parentMars);

	expect_changed_probe_state(qEarth, 1);
	expect_changed_consume_exact(qEarth, {childEarth});
	expect_changed_probe_state(qMars, 1);
	expect_changed_consume_exact(qMars, {childMars});

	wld.set<Status>(childEarth) = {3};

	// Parent is non-fragmenting, so both filtered rows stay in the same changed chunk.
	expect_changed_probe_state(qEarth, 1);
	expect_changed_consume_exact(qEarth, {childEarth});
	expect_changed_probe_state(qMars, 1);
	expect_changed_consume_exact(qMars, {childMars});

	wld.set<Status>(childMars) = {4};

	expect_changed_probe_state(qEarth, 1);
	expect_changed_consume_exact(qEarth, {childEarth});
	expect_changed_probe_state(qMars, 1);
	expect_changed_consume_exact(qMars, {childMars});
}

TEST_CASE("Query Filter - systems") {
	uint32_t expectedCnt = 0;
	uint32_t actualCnt = 0;
	uint32_t wsCnt = 0;
	uint32_t wssCnt = 0;
	TestWorld twld;

	auto e = wld.add();
	wld.add<Position>(e);

	// WriterSystem
	auto ws = wld.system()
								.name("WriterSystem")
								.no<ecs::System_>()
								.all<Position&>()
								.on_each([&](Position& a) {
									++wsCnt;
									(void)a;
								})
								.entity();
	// WriterSystemSilent
	auto wss = wld.system()
								 .name("WriterSystemSilent")
								 .no<ecs::System_>()
								 .all<Position&>()
								 .on_each([&](ecs::Iter& it) {
									 ++wssCnt;
									 auto posRWView = it.sview_mut<Position>();
									 (void)posRWView;
								 })
								 .entity();
	// ReaderSystem
	auto rs = wld.system()
								.name("ReaderSystem")
								.no<ecs::System_>()
								.all<Position>()
								.changed<Position>()
								.on_each([&](ecs::Iter& it) {
									GAIA_EACH(it)++ actualCnt;
								})
								.entity();
	(void)rs;

	// first run always happens
	{
		wld.enable(ws, false);
		wld.enable(wss, false);
		CHECK_FALSE(wld.enabled(ws));
		CHECK_FALSE(wld.enabled(wss));
		CHECK(wld.enabled(rs));

		expectedCnt = 1;
		actualCnt = 0;
		wsCnt = 0;
		wssCnt = 0;
		wld.update();

		CHECK_FALSE(wld.enabled(ws));
		CHECK_FALSE(wld.enabled(wss));
		CHECK(wld.enabled(rs));

		CHECK(actualCnt == expectedCnt);
		CHECK(wsCnt == 0);
		CHECK(wssCnt == 0);
	}
	// no change of position so ReaderSystem should't see any changes
	{
		expectedCnt = 0;
		actualCnt = 0;
		wsCnt = 0;
		wssCnt = 0;
		wld.update();

		CHECK_FALSE(wld.enabled(ws));
		CHECK_FALSE(wld.enabled(wss));
		CHECK(wld.enabled(rs));

		CHECK(actualCnt == expectedCnt);
		CHECK(wsCnt == 0);
		CHECK(wssCnt == 0);
	}
	// update position so ReaderSystem should detect a change
	{
		wld.enable(ws, true);
		CHECK(wld.enabled(ws));
		CHECK_FALSE(wld.enabled(wss));
		CHECK(wld.enabled(rs));

		expectedCnt = 1;
		actualCnt = 0;
		wsCnt = 0;
		wssCnt = 0;
		wld.update();

		CHECK(wld.enabled(ws));
		CHECK_FALSE(wld.enabled(wss));
		CHECK(wld.enabled(rs));

		CHECK(actualCnt == expectedCnt);
		CHECK(wsCnt > 0);
		CHECK(wssCnt == 0);
	}
	// no change of position so ReaderSystem shouldn't see any changes
	{
		wld.enable(ws, false);
		CHECK_FALSE(wld.enabled(ws));
		CHECK_FALSE(wld.enabled(wss));
		CHECK(wld.enabled(rs));

		expectedCnt = 0;
		actualCnt = 0;
		wsCnt = 0;
		wssCnt = 0;
		wld.update();

		CHECK_FALSE(wld.enabled(ws));
		CHECK_FALSE(wld.enabled(wss));
		CHECK(wld.enabled(rs));

		CHECK(actualCnt == expectedCnt);
		CHECK(wsCnt == 0);
		CHECK(wssCnt == 0);
	}
	// silent writer enabled again. If should not trigger an update
	{
		wld.enable(ws, false);
		wld.enable(wss, true);
		CHECK_FALSE(wld.enabled(ws));
		CHECK(wld.enabled(wss));
		CHECK(wld.enabled(rs));

		expectedCnt = 0;
		actualCnt = 0;
		wsCnt = 0;
		wssCnt = 0;
		wld.update();

		CHECK_FALSE(wld.enabled(ws));
		CHECK(wld.enabled(wss));
		CHECK(wld.enabled(rs));

		CHECK(actualCnt == expectedCnt);
		CHECK(wsCnt == 0);
		CHECK(wssCnt > 0);
	}
}

struct Eats {};
struct Healthy {};
static uint32_t g_query_sort_cmp_cnt = 0;
static int compare_position_counted([[maybe_unused]] const ecs::World& world, const void* pData0, const void* pData1) {
	++g_query_sort_cmp_cnt;

	const auto& p0 = *static_cast<const Position*>(pData0);
	const auto& p1 = *static_cast<const Position*>(pData1);
	if (p0.x < p1.x)
		return -1;
	if (p0.x > p1.x)
		return 1;
	return 0;
}
ecs::GroupId
group_by_rel([[maybe_unused]] const ecs::World& world, const ecs::Archetype& archetype, ecs::Entity groupBy) {
	if (archetype.pairs() > 0) {
		auto ids = archetype.ids_view();
		for (auto id: ids) {
			if (!id.pair() || id.id() != groupBy.id())
				continue;

			// Consider the pair's target the groupId
			return id.gen();
		}
	}

	// No group
	return 0;
}

TEST_CASE("Query - group") {
	TestWorld twld;

	ecs::Entity eats = wld.add(); // 16
	ecs::Entity carrot = wld.add(); // 17
	ecs::Entity salad = wld.add(); // 18
	ecs::Entity apple = wld.add(); // 19

	ecs::Entity ents[6];
	GAIA_FOR(6) ents[i] = wld.add(); // 20, 21, 22, 23, 24, 25
	(void)wld.add<Position>();
	(void)wld.add<Healthy>();
	{
		// 26 - Position
		// 27 - Healthy
		wld.build(ents[0]).add<Position>().add({eats, salad}); // 20 <-- Pos, {Eats,Salad}
		wld.build(ents[1]).add<Position>().add({eats, carrot});
		wld.build(ents[2]).add<Position>().add({eats, apple});

		wld.build(ents[3]).add<Position>().add({eats, apple}).add<Healthy>();
		wld.build(ents[4]).add<Position>().add({eats, salad}).add<Healthy>();
		wld.build(ents[5]).add<Position>().add({eats, carrot}).add<Healthy>();
	}
	// This query is going to group entities by what they eat.
	// The query cache is going to contain following 6 archetypes in 3 groups as follows:
	//  - Eats:carrot:
	//     - Position, (Eats, carrot)
	//     - Position, (Eats, carrot), Healthy
	//  - Eats:salad:
	//     - Position, (Eats, salad)
	//     - Position, (Eats, salad), Healthy
	//  - Eats::apple:
	//     - Position, (Eats, apple)
	//     - Position, (Eats, apple), Healthy
	ecs::Entity ents_expected[] = {ents[1], ents[5], // carrot, 21, 25
																 ents[0], ents[4], // salad, 20, 24
																 ents[2], ents[3]}; // apple, 22, 23

	auto checkQuery = [&](ecs::Query& q, //
												std::span<ecs::Entity> ents_expected_view) {
		{
			uint32_t j = 0;
			q.each([&](ecs::Iter& it) {
				auto ents = it.view<ecs::Entity>();
				GAIA_EACH(it) {
					const auto e = ents[i];
					const auto e_wanted = ents_expected_view[j++];
					CHECK(e == e_wanted);
				}
			});
			CHECK(j == (uint32_t)ents_expected_view.size());
		}
		{
			uint32_t j = 0;
			q.each([&](ecs::Entity e) {
				const auto e_wanted = ents_expected_view[j++];
				CHECK(e == e_wanted);
			});
			CHECK(j == (uint32_t)ents_expected_view.size());
		}
	};

	{
		auto qq = wld.query().all<Position>().group_by(eats);

		// group_by partitions the cache but does not order iteration when no group is selected.
		checkQuery(qq, {&ents[0], 6});
		// Grouping on, a group is enforced
		qq.group_id(carrot);
		checkQuery(qq, {&ents_expected[0], 2});
		qq.group_id(salad);
		checkQuery(qq, {&ents_expected[2], 2});
		qq.group_id(apple);
		checkQuery(qq, {&ents_expected[4], 2});
	}

	{
		auto qq = wld.query().all<Position>().group_by(eats, group_by_rel);

		// group_by partitions the cache but does not order iteration when no group is selected.
		checkQuery(qq, {&ents[0], 6});
		// Grouping on, a group is enforced
		qq.group_id(carrot);
		checkQuery(qq, {&ents_expected[0], 2});
		qq.group_id(salad);
		checkQuery(qq, {&ents_expected[2], 2});
		qq.group_id(apple);
		checkQuery(qq, {&ents_expected[4], 2});
	}

	{
		const auto missingFood = wld.add();
		auto qq = wld.query().all<Position>().group_by(eats);
		qq.group_id(missingFood);

		CHECK(qq.count() == 0);
		CHECK(qq.empty());

		uint32_t iterCnt = 0;
		qq.each([&](ecs::Iter& it) {
			iterCnt += it.size();
		});
		CHECK(iterCnt == 0);

		uint32_t entityCnt = 0;
		qq.each([&](ecs::Entity) {
			++entityCnt;
		});
		CHECK(entityCnt == 0);

		cnt::darr<ecs::Entity> entities;
		qq.arr(entities);
		CHECK(entities.empty());

		cnt::darr<Position> positions;
		qq.arr(positions);
		CHECK(positions.empty());
	}
}

TEST_CASE("Query - groups") {
	TestWorld twld;

	const auto eats = wld.add();
	const auto carrot = wld.add();
	const auto salad = wld.add();
	const auto apple = wld.add();
	(void)wld.add<Position>();
	(void)wld.add<Healthy>();

	const auto eNoGroup = wld.add();
	const auto eSalad = wld.add();
	const auto eCarrotA = wld.add();
	const auto eApple = wld.add();
	const auto eCarrotB = wld.add();

	wld.add<Position>(eNoGroup);
	wld.build(eSalad).add<Position>().add({eats, salad});
	wld.build(eCarrotA).add<Position>().add({eats, carrot});
	wld.build(eApple).add<Position>().add({eats, apple});
	wld.build(eCarrotB).add<Position>().add({eats, carrot}).add<Healthy>();

	auto qq = wld.query().all<Position>().group_by(eats);
	cnt::darr<ecs::GroupId> groups;
	qq.groups(groups, true);

	CHECK(groups.size() == 3);
	CHECK(groups[0] == carrot.id());
	CHECK(groups[1] == salad.id());
	CHECK(groups[2] == apple.id());

	uint32_t total = 0;
	GAIA_FOR((uint32_t)groups.size()) {
		qq.group_id(groups[i]);
		total += qq.count();
	}
	CHECK(total == 4);

	const auto banana = wld.add();
	const auto eBanana = wld.add();
	wld.build(eBanana).add<Position>().add({eats, banana});

	qq.groups(groups, true);
	CHECK(groups.size() == 4);
	CHECK(groups[3] == banana.id());
	CHECK(qq.group_id(banana).count() == 1);
}

TEST_CASE("Query - sort") {
	TestWorld twld;

	ecs::Entity e0 = wld.add();
	ecs::Entity e1 = wld.add();
	ecs::Entity e2 = wld.add();
	ecs::Entity e3 = wld.add();

	wld.add<Position>(e0, {2, 0, 0});
	wld.add<Position>(e1, {4, 0, 0});
	wld.add<Position>(e2, {1, 0, 0});
	wld.add<Position>(e3, {3, 0, 0});

	SUBCASE("By entity index") {
		auto q = wld.query().all<Position>().sort_by(
				ecs::EntityBad, []([[maybe_unused]] const ecs::World& world, const void* pData0, const void* pData1) {
					const auto& e0 = *static_cast<const ecs::Entity*>(pData0);
					const auto& e1 = *static_cast<const ecs::Entity*>(pData1);
					return (int)e0.id() - (int)e1.id();
				});
		q.each([&](ecs::Iter& it) {
			auto ents = it.view<ecs::Entity>();
			CHECK(ents[0] == e0);
			CHECK(ents[1] == e1);
			CHECK(ents[2] == e2);
			CHECK(ents[3] == e3);
		});
	}

	SUBCASE("By component value (1)") {
		auto q = wld.query().all<Position>().sort_by<Position>(
				[]([[maybe_unused]] const ecs::World& world, const void* pData0, const void* pData1) {
					const auto& p0 = *static_cast<const Position*>(pData0);
					const auto& p1 = *static_cast<const Position*>(pData1);
					const float diff = p0.x - p1.x;
					if (diff < 0.f)
						return -1;
					if (diff > 0.f)
						return 1;
					return 0;
				});
		q.each([&](ecs::Iter& it) {
			auto ents = it.view<ecs::Entity>();
			CHECK(ents[0] == e2);
			CHECK(ents[1] == e0);
			CHECK(ents[2] == e3);
			CHECK(ents[3] == e1);
		});
	}

	SUBCASE("By component value (2)") {
		auto q = wld.query().all<Position>().sort_by(
				wld.get<Position>(), //
				[]([[maybe_unused]] const ecs::World& world, const void* pData0, const void* pData1) {
					const auto& p0 = *static_cast<const Position*>(pData0);
					const auto& p1 = *static_cast<const Position*>(pData1);
					const float diff = p0.x - p1.x;
					if (diff < 0.f)
						return -1;
					if (diff > 0.f)
						return 1;
					return 0;
				});
		q.each([&](ecs::Iter& it) {
			auto ents = it.view<ecs::Entity>();
			CHECK(ents[0] == e2);
			CHECK(ents[1] == e0);
			CHECK(ents[2] == e3);
			CHECK(ents[3] == e1);
		});

		cnt::darr<ecs::Entity> tmp;

		// Change some archetype
		{
			wld.add<Something>(e0, {false});
			q.each([&tmp](ecs::Iter& it) {
				auto ents = it.view<ecs::Entity>();
				GAIA_EACH(ents) tmp.push_back(ents[i]);
			});

			CHECK(tmp[0] == e2);
			CHECK(tmp[1] == e0);
			CHECK(tmp[2] == e3);
			CHECK(tmp[3] == e1);
		}

		// Add new entity
		auto e4 = wld.add();
		{
			wld.add<Position>(e4, {0, 0, 0});
			tmp.clear();
			q.each([&tmp](ecs::Iter& it) {
				auto ents = it.view<ecs::Entity>();
				GAIA_EACH(ents) tmp.push_back(ents[i]);
			});

			CHECK(tmp[0] == e4);
			CHECK(tmp[1] == e2);
			CHECK(tmp[2] == e0);
			CHECK(tmp[3] == e3);
			CHECK(tmp[4] == e1);
		}

		// Delete entity
		{
			wld.del(e0);
			tmp.clear();
			q.each([&tmp](ecs::Iter& it) {
				auto ents = it.view<ecs::Entity>();
				GAIA_EACH(ents) tmp.push_back(ents[i]);
			});
			CHECK(tmp[0] == e4);
			CHECK(tmp[1] == e2);
			CHECK(tmp[2] == e3);
			CHECK(tmp[3] == e1);
		}
	}

	SUBCASE("Doesn't resort after unrelated component write") {
		wld.add<Something>(e0, {false});
		wld.add<Something>(e1, {false});
		wld.add<Something>(e2, {false});
		wld.add<Something>(e3, {false});

		g_query_sort_cmp_cnt = 0;
		auto q = wld.query().all<Position>().all<Something>().sort_by<Position>(compare_position_counted);

		q.each([](ecs::Iter&) {});
		CHECK(g_query_sort_cmp_cnt > 0);

		g_query_sort_cmp_cnt = 0;
		auto something = wld.set<Something>(e0);
		something.value = true;
		q.each([](ecs::Iter&) {});
		CHECK(g_query_sort_cmp_cnt == 0);
	}

	SUBCASE("Resorts after entity order changes") {
		wld.add<Something>(e0, {false});
		wld.add<Something>(e1, {false});
		wld.add<Something>(e2, {false});
		wld.add<Something>(e3, {false});

		g_query_sort_cmp_cnt = 0;
		auto q = wld.query().all<Position>().all<Something>().sort_by<Position>(compare_position_counted);

		q.each([](ecs::Iter&) {});
		g_query_sort_cmp_cnt = 0;

		auto e4 = wld.add();
		wld.add<Position>(e4, {0, 0, 0});
		wld.add<Something>(e4, {true});
		q.each([](ecs::Iter&) {});
		CHECK(g_query_sort_cmp_cnt > 0);
	}
}

TEST_CASE("CommandBuffer - re-entrant MT commit from observer") {
	TestWorld twld;
	(void)wld.add<Acceleration>();
	ecs::CommandBufferMT cmd(wld);
	const auto e = wld.add();
	wld.add<Position>(e, {1.0f, 2.0f, 3.0f});
	bool reentered = false;

	wld.observer().event(ecs::ObserverEvent::OnSet).all<Position>().on_each([&](ecs::Iter& it) {
		if (reentered)
			return;
		reentered = true;
		const auto target = it.view<ecs::Entity>()[0];
		cmd.add<Acceleration>(target, {9.0f, 8.0f, 7.0f});
		cmd.commit();
	});

	cmd.set<Position>(e, {4.0f, 5.0f, 6.0f});
	cmd.commit();
	CHECK(reentered);
	CHECK(wld.get<Position>(e).x == 4.0f);
	CHECK(wld.has<Acceleration>(e));
	CHECK(wld.get<Acceleration>(e).x == 9.0f);
}

TEST_CASE("CommandBuffer - re-entrant ST queue preserved for next commit") {
	TestWorld twld;
	(void)wld.add<Acceleration>();
	ecs::CommandBufferST cmd(wld);
	const auto e = wld.add();
	bool reentered = false;

	wld.observer().event(ecs::ObserverEvent::OnAdd).all<Position>().on_each([&](ecs::Iter& it) {
		if (reentered)
			return;
		reentered = true;
		const auto tmp = cmd.add();
		cmd.add<Acceleration>(tmp, {3.0f, 4.0f, 5.0f});
		cmd.add<Acceleration>(it.view<ecs::Entity>()[0], {6.0f, 7.0f, 8.0f});
	});

	cmd.add<Position>(e, {1.0f, 2.0f, 3.0f});
	cmd.commit();
	CHECK(reentered);
	CHECK_FALSE(wld.has<Acceleration>(e));

	cmd.commit();
	CHECK(wld.has<Acceleration>(e));
	CHECK(wld.get<Acceleration>(e).x == 6.0f);
	CHECK(wld.query().all<Acceleration>().count() == 2);
}

TEST_CASE("CommandBuffer - ST ADD and SET observer semantics") {
	TestWorld twld;
	ecs::CommandBufferST cmd(wld);
	const auto eExisting = wld.add();
	wld.add<Position>(eExisting, {1.0f, 0.0f, 0.0f});
	const auto eNew = wld.add();

	uint32_t onAddExisting = 0;
	uint32_t onAddNew = 0;
	uint32_t onSetExisting = 0;
	uint32_t onSetNew = 0;
	wld.observer().event(ecs::ObserverEvent::OnAdd).all<Position>().on_each([&](ecs::Iter& it) {
		const auto ev = it.view<ecs::Entity>();
		GAIA_EACH(it) {
			if (ev[i] == eExisting)
				++onAddExisting;
			else if (ev[i] == eNew)
				++onAddNew;
		}
	});
	wld.observer().event(ecs::ObserverEvent::OnSet).all<Position>().on_each([&](ecs::Iter& it) {
		const auto ev = it.view<ecs::Entity>();
		GAIA_EACH(it) {
			if (ev[i] == eExisting)
				++onSetExisting;
			else if (ev[i] == eNew)
				++onSetNew;
		}
	});

	cmd.add<Position>(eExisting);
	cmd.set<Position>(eExisting, {10.0f, 0.0f, 0.0f});
	cmd.add<Position>(eNew);
	cmd.set<Position>(eNew, {20.0f, 0.0f, 0.0f});
	cmd.commit();

	CHECK(wld.get<Position>(eExisting).x == 10.0f);
	CHECK(wld.get<Position>(eNew).x == 20.0f);
	CHECK(onAddExisting == 0);
	CHECK(onSetExisting == 1);
	CHECK(onAddNew == 1);
	CHECK(onSetNew == 1);
}

TEST_CASE("CommandBuffer - empty runtime sparse tag") {
	TestWorld twld;
	const auto& emptySparseTag = add_runtime_component(wld, "Runtime_EmptySparseTag", 0, ecs::DataStorageType::Sparse, 0);
	ecs::CommandBufferST cmd(wld);
	const auto e = wld.add();
	cmd.add(e, emptySparseTag.entity);
	cmd.commit();
	CHECK(wld.has(e, emptySparseTag.entity));
}

TEST_CASE("CommandBuffer - ADD and SET in same batch triggers OnSet") {
	TestWorld twld;
	uint32_t addHits = 0;
	uint32_t setHits = 0;
	wld.observer().event(ecs::ObserverEvent::OnAdd).all<Position>().on_each([&](ecs::Iter&) {
		++addHits;
	});
	wld.observer().event(ecs::ObserverEvent::OnSet).all<Position>().on_each([&](ecs::Iter&) {
		++setHits;
	});

	const auto e = wld.add();
	ecs::CommandBufferST cmd(wld);
	cmd.add<Position>(e, {1.0f, 2.0f, 3.0f});
	cmd.set<Position>(e, {4.0f, 5.0f, 6.0f});
	cmd.commit();

	CHECK(wld.has<Position>(e));
	CHECK(wld.get<Position>(e).x == 4.0f);
	CHECK(addHits == 1);
	CHECK(setHits == 1);
}

TEST_CASE("CommandBuffer - rejected CantCombine add skips payload write") {
	TestWorld twld;
	const auto compPos = wld.add<Position>().entity;
	const auto compAcc = wld.add<Acceleration>().entity;
	wld.add(compAcc, ecs::Pair(ecs::CantCombine, compPos));

	const auto e = wld.add();
	wld.add<Position>(e, {1.0f, 2.0f, 3.0f});

#if !GAIA_ASSERT_ENABLED
	ecs::CommandBufferST cmdReject(wld);
	cmdReject.add<Acceleration>(e, {9.0f, 8.0f, 7.0f});
	cmdReject.commit();

	CHECK(wld.has<Position>(e));
	CHECK_FALSE(wld.has<Acceleration>(e));
	CHECK(wld.get<Position>(e).x == 1.0f);
#endif

	// Adding an already-present component still updates its payload without a duplicate OnAdd.
	uint32_t addHits = 0;
	wld.observer().event(ecs::ObserverEvent::OnAdd).all<Position>().on_each([&](ecs::Iter&) {
		++addHits;
	});
	ecs::CommandBufferST cmdDup(wld);
	cmdDup.add<Position>(e, {4.0f, 5.0f, 6.0f});
	cmdDup.commit();
	CHECK(addHits == 0);
	CHECK(wld.get<Position>(e).x == 4.0f);
}
