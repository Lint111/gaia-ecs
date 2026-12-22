#include "test_common.h"
#include "test_query_core_shared.h"

template <typename TQuery>
void Test_Query_All_Any_Or_Semantics() {
	constexpr bool UseCachedQuery = use_cached_query_v<TQuery>;

	TestWorld twld;
	struct Cable {};
	struct Device {};
	struct Powered {};
	struct ConnectedTo {};

	const auto connectedTo = wld.add<ConnectedTo>().entity;

	const auto devA = wld.add();
	const auto devB = wld.add();
	wld.add<Device>(devA);

	const auto cablePlain = wld.add();
	wld.add<Cable>(cablePlain);

	const auto cableDevice = wld.add();
	wld.add<Cable>(cableDevice);
	wld.add<Device>(cableDevice);

	const auto cablePowered = wld.add();
	wld.add<Cable>(cablePowered);
	wld.add<Powered>(cablePowered);
	wld.add(cablePowered, {connectedTo, devB});

	const auto cableBoth = wld.add();
	wld.add<Cable>(cableBoth);
	wld.add<Device>(cableBoth);
	wld.add<Powered>(cableBoth);
	wld.add(cableBoth, {connectedTo, devA});

	// Not a cable - should never match queries that require Cable.
	const auto deviceOnly = wld.add();
	wld.add<Device>(deviceOnly);
	(void)deviceOnly;

	auto qAll = make_query<UseCachedQuery>(wld).template all<Cable>().template all<Device>();
	CHECK(qAll.count() == 2);
	expect_exact_entities(qAll, {cableDevice, cableBoth});

	// `any<Device>()` is optional: it does not filter out cables without Device.
	auto qAny = make_query<UseCachedQuery>(wld).template all<Cable>().template any<Device>();
	CHECK(qAny.count() == 4);
	expect_exact_entities(qAny, {cablePlain, cableDevice, cablePowered, cableBoth});

	// OR-chain: cable must satisfy at least one OR term.
	auto qOr = make_query<UseCachedQuery>(wld).template all<Cable>().template or_<Device>().template or_<Powered>();
	CHECK(qOr.count() == 3);
	expect_exact_entities(qOr, {cableDevice, cablePowered, cableBoth});

	auto qAnyExpr = make_query<UseCachedQuery>(wld).add("Cable, ?Device");
	CHECK(qAnyExpr.count() == 4);
	expect_exact_entities(qAnyExpr, {cablePlain, cableDevice, cablePowered, cableBoth});

	auto qOrExpr = make_query<UseCachedQuery>(wld).add("Cable, Device || Powered");
	CHECK(qOrExpr.count() == 3);
	expect_exact_entities(qOrExpr, {cableDevice, cablePowered, cableBoth});

	// Optional dependent term: if ConnectedTo exists, the target must be a Device.
	auto qOptionalDependent = make_query<UseCachedQuery>(wld).add("Cable, ?(ConnectedTo, $device), Device($device)");
	CHECK(qOptionalDependent.count() == 3);
	expect_exact_entities(qOptionalDependent, {cablePlain, cableDevice, cableBoth});
}

TEST_CASE("Query - all/any/or semantics") {
	SUBCASE("Cached query") {
		Test_Query_All_Any_Or_Semantics<ecs::Query>();
	}
	SUBCASE("Non-cached query") {
		Test_Query_All_Any_Or_Semantics<QueryUncached>();
	}
}

template <typename TQuery>
void Test_Query_Local_Short_Name_Ambiguity() {
	constexpr bool UseCachedQuery = use_cached_query_v<TQuery>;

	TestWorld twld;

	struct Rack {
		struct Device {};
	};
	struct Bus {
		struct Device {};
	};

	const auto rackEntity = wld.add();
	const auto busEntity = wld.add();
	wld.add<typename Rack::Device>(rackEntity);
	wld.add<typename Bus::Device>(busEntity);

	CHECK(wld.get("Device") == ecs::EntityBad);

	auto qRack = make_query<UseCachedQuery>(wld).template all<typename Rack::Device>();
	CHECK(qRack.count() == 1);
	expect_exact_entities(qRack, {rackEntity});

	auto qBus = make_query<UseCachedQuery>(wld).template all<typename Bus::Device>();
	CHECK(qBus.count() == 1);
	expect_exact_entities(qBus, {busEntity});
}

TEST_CASE("Query - local short-name ambiguity") {
	SUBCASE("Cached query") {
		Test_Query_Local_Short_Name_Ambiguity<ecs::Query>();
	}
	SUBCASE("Non-cached query") {
		Test_Query_Local_Short_Name_Ambiguity<QueryUncached>();
	}
}

template <typename TQuery>
void Test_Query_Variables() {
	constexpr bool UseCachedQuery = use_cached_query_v<TQuery>;

	TestWorld twld;

	struct Cable {};
	struct Device {};
	struct ConnectedTo {};

	const auto connectedTo = wld.add<ConnectedTo>().entity;
	const auto deviceA = wld.add();
	const auto deviceB = wld.add();
	wld.add<Device>(deviceA);

	const auto cableA = wld.add();
	wld.add<Cable>(cableA);
	wld.add(cableA, {connectedTo, deviceA});

	const auto cableB = wld.add();
	wld.add<Cable>(cableB);
	wld.add(cableB, {connectedTo, deviceB});

	const auto cableC = wld.add();
	wld.add<Cable>(cableC);

	auto qApi = make_query<UseCachedQuery>(wld) //
									.template all<Cable>()
									.all(ecs::Pair(connectedTo, ecs::Var0))
									.template all<Device>(ecs::QueryTermOptions{}.src(ecs::Var0));
	CHECK(qApi.count() == 1);
	expect_exact_entities(qApi, {cableA});

	auto qExpr = make_query<UseCachedQuery>(wld).add("Cable, (ConnectedTo, $device), Device($device)");
	CHECK(qExpr.count() == 1);
	expect_exact_entities(qExpr, {cableA});
}

TEST_CASE("Query - variables") {
	SUBCASE("Cached query") {
		Test_Query_Variables<ecs::Query>();
	}
	SUBCASE("Non-cached query") {
		Test_Query_Variables<QueryUncached>();
	}
}

template <typename TQuery>
void Test_Query_SourceOr_VariableOr_Interaction() {
	constexpr bool UseCachedQuery = use_cached_query_v<TQuery>;

	struct Cable {};
	struct Device {};
	struct ConnectedTo {};

	// Unmatched source OR must not bypass variable OR terms.
	{
		TestWorld twld;
		const auto connectedTo = wld.add<ConnectedTo>().entity;

		const auto source = wld.add();
		const auto deviceA = wld.add();

		const auto cableA = wld.add();
		wld.add<Cable>(cableA);
		wld.add(cableA, {connectedTo, deviceA});

		const auto cableB = wld.add();
		wld.add<Cable>(cableB);

		auto q = make_query<UseCachedQuery>(wld)
								 .template all<Cable>()
								 .template or_<Device>(ecs::QueryTermOptions{}.src(source))
								 .or_(ecs::Pair(connectedTo, ecs::Var0));
		CHECK(q.count() == 1);
		expect_exact_entities(q, {cableA});
	}

	// Matched source OR can satisfy OR-group globally, so variable OR may be skipped.
	{
		TestWorld twld;
		const auto connectedTo = wld.add<ConnectedTo>().entity;

		const auto source = wld.add();
		wld.add<Device>(source);
		const auto deviceA = wld.add();

		const auto cableA = wld.add();
		wld.add<Cable>(cableA);
		wld.add(cableA, {connectedTo, deviceA});

		const auto cableB = wld.add();
		wld.add<Cable>(cableB);

		auto q = make_query<UseCachedQuery>(wld)
								 .template all<Cable>()
								 .template or_<Device>(ecs::QueryTermOptions{}.src(source))
								 .or_(ecs::Pair(connectedTo, ecs::Var0));
		CHECK(q.count() == 2);
		expect_exact_entities(q, {cableA, cableB});
	}
}

TEST_CASE("Query - source or and variable or interaction") {
	SUBCASE("Cached query") {
		Test_Query_SourceOr_VariableOr_Interaction<ecs::Query>();
	}
	SUBCASE("Non-cached query") {
		Test_Query_SourceOr_VariableOr_Interaction<QueryUncached>();
	}
}

template <typename TQuery>
void Test_Query_VariableOr_Backtracking_SkipBranch() {
	constexpr bool UseCachedQuery = use_cached_query_v<TQuery>;

	TestWorld twld;
	struct Cable {};
	struct Device {};
	struct ConnectedTo {};
	struct LinkedTo {};

	const auto connectedTo = wld.add<ConnectedTo>().entity;
	const auto linkedTo = wld.add<LinkedTo>().entity;

	const auto deviceA = wld.add();
	const auto deviceB = wld.add();
	wld.add<Device>(deviceB);

	const auto cable = wld.add();
	wld.add<Cable>(cable);
	wld.add(cable, {connectedTo, deviceA});
	wld.add(cable, {linkedTo, deviceB});

	// First OR term can bind $d to a non-device. The solver must be able to skip it
	// and backtrack into the second OR term.
	auto qApi = make_query<UseCachedQuery>(wld)
									.template all<Cable>()
									.template all<Device>(ecs::QueryTermOptions{}.src(ecs::Var0))
									.or_(ecs::Pair(connectedTo, ecs::Var0))
									.or_(ecs::Pair(linkedTo, ecs::Var0));
	CHECK(qApi.count() == 1);
	expect_exact_entities(qApi, {cable});

	auto qExpr = make_query<UseCachedQuery>(wld).add("Cable, Device($d), (ConnectedTo, $d) || (LinkedTo, $d)");
	CHECK(qExpr.count() == 1);
	expect_exact_entities(qExpr, {cable});
}

TEST_CASE("Query - variable or backtracking skip branch") {
	SUBCASE("Cached query") {
		Test_Query_VariableOr_Backtracking_SkipBranch<ecs::Query>();
	}
	SUBCASE("Non-cached query") {
		Test_Query_VariableOr_Backtracking_SkipBranch<QueryUncached>();
	}
}

template <typename TQuery>
void Test_Query_Variables_Advanced() {
	constexpr bool UseCachedQuery = use_cached_query_v<TQuery>;

	// Variable target reused by multiple terms + source lookup.
	{
		TestWorld twld;
		struct Cable {};
		struct ActiveDevice {};
		struct ConnectedTo {};
		struct PoweredBy {};

		const auto connectedTo = wld.add<ConnectedTo>().entity;
		const auto poweredBy = wld.add<PoweredBy>().entity;
		const auto deviceA = wld.add();
		const auto deviceB = wld.add();
		wld.add<ActiveDevice>(deviceA);

		const auto cableA = wld.add();
		wld.add<Cable>(cableA);
		wld.add(cableA, {connectedTo, deviceA});
		wld.add(cableA, {poweredBy, deviceA});

		const auto cableB = wld.add();
		wld.add<Cable>(cableB);
		wld.add(cableB, {connectedTo, deviceA});
		wld.add(cableB, {poweredBy, deviceB});

		auto qApi = make_query<UseCachedQuery>(wld) //
										.template all<Cable>()
										.all(ecs::Pair(connectedTo, ecs::Var0))
										.all(ecs::Pair(poweredBy, ecs::Var0))
										.template all<ActiveDevice>(ecs::QueryTermOptions{}.src(ecs::Var0));
		CHECK(qApi.count() == 1);
		expect_exact_entities(qApi, {cableA});

		auto qExpr = make_query<UseCachedQuery>(wld).add("Cable, (ConnectedTo, $d), (PoweredBy, $d), ActiveDevice($d)");
		CHECK(qExpr.count() == 1);
		expect_exact_entities(qExpr, {cableA});
	}

	// NOT term with variable source.
	{
		TestWorld twld;
		struct Cable {};
		struct ConnectedTo {};
		struct Blocked {};

		const auto connectedTo = wld.add<ConnectedTo>().entity;
		const auto deviceA = wld.add();
		const auto deviceB = wld.add();
		wld.add<Blocked>(deviceA);

		const auto cableA = wld.add();
		wld.add<Cable>(cableA);
		wld.add(cableA, {connectedTo, deviceA});

		const auto cableB = wld.add();
		wld.add<Cable>(cableB);
		wld.add(cableB, {connectedTo, deviceB});

		auto qApi = make_query<UseCachedQuery>(wld) //
										.template all<Cable>()
										.all(ecs::Pair(connectedTo, ecs::Var0))
										.template no<Blocked>(ecs::QueryTermOptions{}.src(ecs::Var0));
		CHECK(qApi.count() == 1);
		expect_exact_entities(qApi, {cableB});

		auto qExpr = make_query<UseCachedQuery>(wld).add("Cable, (ConnectedTo, $d), !Blocked($d)");
		CHECK(qExpr.count() == 1);
		expect_exact_entities(qExpr, {cableB});
	}

	// Variable in the relation side of a pair.
	{
		TestWorld twld;
		struct Cable {};
		struct ConnectedTo {};
		struct LinkedTo {};

		const auto connectedTo = wld.add<ConnectedTo>().entity;
		const auto linkedTo = wld.add<LinkedTo>().entity;
		const auto nodeA = wld.add();
		const auto nodeB = wld.add();

		const auto cableA = wld.add();
		wld.add<Cable>(cableA);
		wld.add(cableA, {connectedTo, nodeA});
		wld.add(cableA, {connectedTo, nodeB});

		const auto cableB = wld.add();
		wld.add<Cable>(cableB);
		wld.add(cableB, {connectedTo, nodeA});
		wld.add(cableB, {linkedTo, nodeB});

		auto qApi = make_query<UseCachedQuery>(wld)
										.template all<Cable>()
										.all(ecs::Pair(ecs::Var0, nodeA))
										.all(ecs::Pair(ecs::Var0, nodeB));
		CHECK(qApi.count() == 1);
		expect_exact_entities(qApi, {cableA});

		auto qExpr = make_query<UseCachedQuery>(wld).add("Cable, ($rel, %e), ($rel, %e)", nodeA.value(), nodeB.value());
		CHECK(qExpr.count() == 1);
		expect_exact_entities(qExpr, {cableA});
	}

	// Multiple independent variables in the same query.
	{
		TestWorld twld;
		struct Cable {};
		struct Device {};
		struct PowerNode {};
		struct ConnectedTo {};
		struct PoweredBy {};

		const auto connectedTo = wld.add<ConnectedTo>().entity;
		const auto poweredBy = wld.add<PoweredBy>().entity;
		const auto deviceA = wld.add();
		const auto deviceB = wld.add();
		wld.add<Device>(deviceA);
		wld.add<PowerNode>(deviceB);

		const auto cableAB = wld.add();
		wld.add<Cable>(cableAB);
		wld.add(cableAB, {connectedTo, deviceA});
		wld.add(cableAB, {poweredBy, deviceB});

		const auto cableAA = wld.add();
		wld.add<Cable>(cableAA);
		wld.add(cableAA, {connectedTo, deviceA});
		wld.add(cableAA, {poweredBy, deviceA});

		auto qApi = make_query<UseCachedQuery>(wld) //
										.template all<Cable>()
										.all(ecs::Pair(connectedTo, ecs::Var0))
										.all(ecs::Pair(poweredBy, ecs::Var1))
										.template all<Device>(ecs::QueryTermOptions{}.src(ecs::Var0))
										.template all<PowerNode>(ecs::QueryTermOptions{}.src(ecs::Var1));
		CHECK(qApi.count() == 1);
		expect_exact_entities(qApi, {cableAB});

		auto qExpr = make_query<UseCachedQuery>(wld).add(
				"Cable, (ConnectedTo, $src), (PoweredBy, $dst), Device($src), PowerNode($dst)");
		CHECK(qExpr.count() == 1);
		expect_exact_entities(qExpr, {cableAB});
	}

	// Variable source lookup with traversal filters and depth limits.
	{
		TestWorld twld;
		struct Cable {};
		struct ConnectedTo {};
		struct Level {
			uint32_t value;
		};

		const auto connectedTo = wld.add<ConnectedTo>().entity;
		const auto root = wld.add();
		const auto planet = wld.add();
		const auto dock = wld.add();
		wld.child(planet, root);
		wld.child(dock, planet);

		const auto cableDock = wld.add();
		wld.add<Cable>(cableDock);
		wld.add(cableDock, {connectedTo, dock});

		const auto cablePlanet = wld.add();
		wld.add<Cable>(cablePlanet);
		wld.add(cablePlanet, {connectedTo, planet});

		const auto cableRoot = wld.add();
		wld.add<Cable>(cableRoot);
		wld.add(cableRoot, {connectedTo, root});

		auto qSelfUp = make_query<UseCachedQuery>(wld)
											 .template all<Cable>()
											 .all(ecs::Pair(connectedTo, ecs::Var0))
											 .template all<Level>(ecs::QueryTermOptions{}.src(ecs::Var0).trav());
		auto qUpOnly = make_query<UseCachedQuery>(wld)
											 .template all<Cable>()
											 .all(ecs::Pair(connectedTo, ecs::Var0))
											 .template all<Level>(ecs::QueryTermOptions{}.src(ecs::Var0).trav_up());
		auto qParentOnly = make_query<UseCachedQuery>(wld)
													 .template all<Cable>()
													 .all(ecs::Pair(connectedTo, ecs::Var0))
													 .template all<Level>(ecs::QueryTermOptions{}.src(ecs::Var0).trav_parent());
		auto qSelfDepth1 = make_query<UseCachedQuery>(wld)
													 .template all<Cable>()
													 .all(ecs::Pair(connectedTo, ecs::Var0))
													 .template all<Level>(ecs::QueryTermOptions{}.src(ecs::Var0).trav().trav_depth(1));

		CHECK(qSelfUp.count() == 0);
		CHECK(qUpOnly.count() == 0);
		CHECK(qParentOnly.count() == 0);
		CHECK(qSelfDepth1.count() == 0);
		expect_exact_entities(qSelfUp, {});
		expect_exact_entities(qUpOnly, {});
		expect_exact_entities(qParentOnly, {});
		expect_exact_entities(qSelfDepth1, {});

		wld.add<Level>(dock, {1});
		CHECK(qSelfUp.count() == 1);
		CHECK(qUpOnly.count() == 0);
		CHECK(qParentOnly.count() == 0);
		CHECK(qSelfDepth1.count() == 1);
		expect_exact_entities(qSelfUp, {cableDock});
		expect_exact_entities(qUpOnly, {});
		expect_exact_entities(qParentOnly, {});
		expect_exact_entities(qSelfDepth1, {cableDock});

		wld.del<Level>(dock);
		wld.add<Level>(planet, {2});
		CHECK(qSelfUp.count() == 2);
		CHECK(qUpOnly.count() == 1);
		CHECK(qParentOnly.count() == 1);
		CHECK(qSelfDepth1.count() == 2);
		expect_exact_entities(qSelfUp, {cableDock, cablePlanet});
		expect_exact_entities(qUpOnly, {cableDock});
		expect_exact_entities(qParentOnly, {cableDock});
		expect_exact_entities(qSelfDepth1, {cableDock, cablePlanet});

		wld.del<Level>(planet);
		wld.add<Level>(root, {3});
		CHECK(qSelfUp.count() == 3);
		CHECK(qUpOnly.count() == 2);
		CHECK(qParentOnly.count() == 1);
		CHECK(qSelfDepth1.count() == 2);
		expect_exact_entities(qSelfUp, {cableDock, cablePlanet, cableRoot});
		expect_exact_entities(qUpOnly, {cableDock, cablePlanet});
		expect_exact_entities(qParentOnly, {cablePlanet});
		expect_exact_entities(qSelfDepth1, {cablePlanet, cableRoot});
	}

	// `$this` explicitly targets the default source.
	{
		TestWorld twld;
		struct Cable {};
		struct Device {};

		const auto cableA = wld.add();
		wld.add<Cable>(cableA);
		wld.add<Device>(cableA);

		const auto cableB = wld.add();
		wld.add<Cable>(cableB);

		auto qImplicit = make_query<UseCachedQuery>(wld).add("Cable, Device");
		auto qExplicit = make_query<UseCachedQuery>(wld).add("Cable, Device($this)");

		CHECK(qImplicit.count() == 1);
		CHECK(qExplicit.count() == 1);
		expect_exact_entities(qImplicit, {cableA});
		expect_exact_entities(qExplicit, {cableA});
	}
}

TEST_CASE("Query - variables advanced") {
	SUBCASE("Cached query") {
		Test_Query_Variables_Advanced<ecs::Query>();
	}
	SUBCASE("Non-cached query") {
		Test_Query_Variables_Advanced<QueryUncached>();
	}
}

TEST_CASE("Query - variable source ignores stale recycled handles") {
	TestWorld twld;

	struct Ship {};
	struct PlanetTag {};

	const auto earth = wld.add();
	wld.add<PlanetTag>(earth);

	const auto ship = wld.add();
	wld.add<Ship>(ship);

	auto q = wld.query().all<Ship>().all<PlanetTag>(ecs::QueryTermOptions{}.src(ecs::Var0));

	q.set_var(ecs::Var0, earth);
	CHECK(q.count() == 1);
	expect_exact_entities(q, {ship});

	wld.del(earth);
	wld.update();

	ecs::Entity recycled = ecs::EntityBad;
	cnt::darr<ecs::Entity> extras;
	for (uint32_t i = 0; i < 64 && recycled == ecs::EntityBad; ++i) {
		const auto candidate = wld.add();
		if (candidate.id() == earth.id())
			recycled = candidate;
		else
			extras.push_back(candidate);
	}

	CHECK(recycled != ecs::EntityBad);
	CHECK(recycled.gen() != earth.gen());

	q.set_var(ecs::Var0, earth);
	CHECK(q.count() == 0);
	expect_exact_entities(q, {});

	wld.add<PlanetTag>(recycled);
	q.set_var(ecs::Var0, recycled);
	CHECK(q.count() == 1);
	expect_exact_entities(q, {ship});
}

TEST_CASE("Query - variable pair target ignores stale recycled handles") {
	TestWorld twld;

	struct Ship {};
	struct LocatedIn {};

	const auto locatedIn = wld.add<LocatedIn>().entity;
	const auto earth = wld.add();
	const auto ship = wld.add();
	wld.add<Ship>(ship);
	wld.add(ship, ecs::Pair(locatedIn, earth));

	auto q = wld.query().all<Ship>().all(ecs::Pair(locatedIn, ecs::Var0));

	q.set_var(ecs::Var0, earth);
	CHECK(q.count() == 1);
	expect_exact_entities(q, {ship});

	wld.del(earth);
	wld.update();

	ecs::Entity recycled = ecs::EntityBad;
	for (uint32_t i = 0; i < 64 && recycled == ecs::EntityBad; ++i) {
		const auto candidate = wld.add();
		if (candidate.id() == earth.id())
			recycled = candidate;
	}

	CHECK(recycled != ecs::EntityBad);
	CHECK(recycled.gen() != earth.gen());

	q.set_var(ecs::Var0, earth);
	CHECK(q.count() == 0);
	expect_exact_entities(q, {});

	wld.add(ship, ecs::Pair(locatedIn, recycled));
	q.set_var(ecs::Var0, recycled);
	CHECK(q.count() == 1);
	expect_exact_entities(q, {ship});
}

template <typename TQuery>
void Test_Query_Variables_MultiVar() {
	constexpr bool UseCachedQuery = use_cached_query_v<TQuery>;

	// 3 independent vars with type checks on all variable sources.
	{
		TestWorld twld;
		struct Cable {};
		struct Device {};
		struct PowerNode {};
		struct Planet {};
		struct ConnectedTo {};
		struct PoweredBy {};
		struct DockedTo {};

		const auto connectedTo = wld.add<ConnectedTo>().entity;
		const auto poweredBy = wld.add<PoweredBy>().entity;
		const auto dockedTo = wld.add<DockedTo>().entity;

		const auto devA = wld.add();
		const auto devB = wld.add();
		const auto powerA = wld.add();
		const auto powerB = wld.add();
		const auto planetA = wld.add();
		const auto asteroid = wld.add();

		wld.add<Device>(devA);
		wld.add<PowerNode>(powerA);
		wld.add<Planet>(planetA);

		const auto cableGood = wld.add();
		wld.add<Cable>(cableGood);
		wld.add(cableGood, {connectedTo, devA});
		wld.add(cableGood, {poweredBy, powerA});
		wld.add(cableGood, {dockedTo, planetA});

		const auto cableWrongPower = wld.add();
		wld.add<Cable>(cableWrongPower);
		wld.add(cableWrongPower, {connectedTo, devA});
		wld.add(cableWrongPower, {poweredBy, powerB});
		wld.add(cableWrongPower, {dockedTo, planetA});

		const auto cableWrongDevice = wld.add();
		wld.add<Cable>(cableWrongDevice);
		wld.add(cableWrongDevice, {connectedTo, devB});
		wld.add(cableWrongDevice, {poweredBy, powerA});
		wld.add(cableWrongDevice, {dockedTo, planetA});

		const auto cableWrongDock = wld.add();
		wld.add<Cable>(cableWrongDock);
		wld.add(cableWrongDock, {connectedTo, devA});
		wld.add(cableWrongDock, {poweredBy, powerA});
		wld.add(cableWrongDock, {dockedTo, asteroid});

		const auto cableMulti = wld.add();
		wld.add<Cable>(cableMulti);
		wld.add(cableMulti, {connectedTo, devA});
		wld.add(cableMulti, {connectedTo, devB});
		wld.add(cableMulti, {poweredBy, powerA});
		wld.add(cableMulti, {poweredBy, powerB});
		wld.add(cableMulti, {dockedTo, planetA});

		auto qApi = make_query<UseCachedQuery>(wld) //
										.template all<Cable>()
										.all(ecs::Pair(connectedTo, ecs::Var0))
										.all(ecs::Pair(poweredBy, ecs::Var1))
										.all(ecs::Pair(dockedTo, ecs::Var2))
										.template all<Device>(ecs::QueryTermOptions{}.src(ecs::Var0))
										.template all<PowerNode>(ecs::QueryTermOptions{}.src(ecs::Var1))
										.template all<Planet>(ecs::QueryTermOptions{}.src(ecs::Var2));
		CHECK(qApi.count() == 2);
		expect_exact_entities(qApi, {cableGood, cableMulti});

		auto qExpr = make_query<UseCachedQuery>(wld).add(
				"Cable, (ConnectedTo, $dev), (PoweredBy, $pwr), (DockedTo, $pl), Device($dev), PowerNode($pwr), Planet($pl)");
		CHECK(qExpr.count() == 2);
		expect_exact_entities(qExpr, {cableGood, cableMulti});

		// Same query semantics with shuffled term order.
		auto qExprShuffled = make_query<UseCachedQuery>(wld).add(
				"Cable, Device($dev), Planet($pl), PowerNode($pwr), (DockedTo, $pl), (PoweredBy, $pwr), (ConnectedTo, $dev)");
		CHECK(qExprShuffled.count() == 2);
		expect_exact_entities(qExprShuffled, {cableGood, cableMulti});
	}

	// Source-dependent variable binding: bind Var2 from a term sourced by Var0.
	{
		TestWorld twld;
		struct Relay {};
		struct PrimaryOnline {};
		struct SecondaryOnline {};
		struct RegionTag {};
		struct Primary {};
		struct Secondary {};
		struct LocatedIn {};

		const auto primary = wld.add<Primary>().entity;
		const auto secondary = wld.add<Secondary>().entity;
		const auto locatedIn = wld.add<LocatedIn>().entity;

		const auto devA = wld.add();
		const auto devB = wld.add();
		const auto backupA = wld.add();
		const auto backupB = wld.add();
		const auto regionA = wld.add();
		const auto regionB = wld.add();

		wld.add<PrimaryOnline>(devA);
		wld.add<PrimaryOnline>(devB);
		wld.add<SecondaryOnline>(backupA);
		wld.add<RegionTag>(regionA);

		wld.add(devA, {locatedIn, regionA});
		wld.add(devB, {locatedIn, regionB});

		const auto relayGood = wld.add();
		wld.add<Relay>(relayGood);
		wld.add(relayGood, {primary, devA});
		wld.add(relayGood, {secondary, backupA});

		const auto relayBadRegion = wld.add();
		wld.add<Relay>(relayBadRegion);
		wld.add(relayBadRegion, {primary, devB});
		wld.add(relayBadRegion, {secondary, backupA});

		const auto relayBadSecondary = wld.add();
		wld.add<Relay>(relayBadSecondary);
		wld.add(relayBadSecondary, {primary, devA});
		wld.add(relayBadSecondary, {secondary, backupB});

		auto qApi = make_query<UseCachedQuery>(wld) //
										.template all<Relay>()
										.all(ecs::Pair(primary, ecs::Var0))
										.all(ecs::Pair(secondary, ecs::Var1))
										.all(ecs::Pair(locatedIn, ecs::Var2), ecs::QueryTermOptions{}.src(ecs::Var0))
										.template all<PrimaryOnline>(ecs::QueryTermOptions{}.src(ecs::Var0))
										.template all<SecondaryOnline>(ecs::QueryTermOptions{}.src(ecs::Var1))
										.template all<RegionTag>(ecs::QueryTermOptions{}.src(ecs::Var2));
		CHECK(qApi.count() == 1);
		expect_exact_entities(qApi, {relayGood});
	}
}

TEST_CASE("Query - variables multivar") {
	SUBCASE("Cached query") {
		Test_Query_Variables_MultiVar<ecs::Query>();
	}
	SUBCASE("Non-cached query") {
		Test_Query_Variables_MultiVar<QueryUncached>();
	}
}

template <typename TQuery>
void Test_Query_RuntimeParams() {
	constexpr bool UseCachedQuery = use_cached_query_v<TQuery>;

	TestWorld twld;
	struct SpaceShip {};
	struct Planet {};
	struct DockedTo {};
	struct Military {};
	struct Civilian {};

	const auto dockedTo = wld.add<DockedTo>().entity;

	const auto earth = wld.add();
	const auto mars = wld.add();
	const auto moon = wld.add();
	wld.add<Planet>(earth);
	wld.add<Planet>(mars);

	const auto shipEarth = wld.add();
	wld.add<SpaceShip>(shipEarth);
	wld.add<Military>(shipEarth);
	wld.add(shipEarth, {dockedTo, earth});

	const auto shipMars = wld.add();
	wld.add<SpaceShip>(shipMars);
	wld.add(shipMars, {dockedTo, mars});

	const auto shipMoon = wld.add();
	wld.add<SpaceShip>(shipMoon);
	wld.add(shipMoon, {dockedTo, moon});

	const auto shipFree = wld.add();
	wld.add<SpaceShip>(shipFree);
	wld.add<Civilian>(shipFree);

	// Baseline expression parsing sanity checks.
	auto qSpaceShip = make_query<UseCachedQuery>(wld).add("SpaceShip");
	CHECK(qSpaceShip.count() == 4);
	expect_exact_entities(qSpaceShip, {shipEarth, shipMars, shipMoon, shipFree});

	auto qOrBaseline = make_query<UseCachedQuery>(wld).add("Military || Civilian");
	CHECK(qOrBaseline.count() == 2);
	expect_exact_entities(qOrBaseline, {shipEarth, shipFree});

	// Optional term + dependent term:
	// match all spaceships, and when DockedTo exists require that target to be a Planet.
	auto qOptional = make_query<UseCachedQuery>(wld).add("SpaceShip, ?(DockedTo, $planet), Planet($planet)");
	CHECK(qOptional.count() == 3);
	expect_exact_entities(qOptional, {shipEarth, shipMars, shipFree});

	// OR-chain syntax maps to query::or_.
	auto qOr = make_query<UseCachedQuery>(wld).add("SpaceShip, Military || Civilian");
	CHECK(qOr.count() == 2);
	expect_exact_entities(qOr, {shipEarth, shipFree});

	// Non-string OR API alias.
	auto qOrApi =
			make_query<UseCachedQuery>(wld).template all<SpaceShip>().template or_<Military>().template or_<Civilian>();
	CHECK(qOrApi.count() == 2);
	expect_exact_entities(qOrApi, {shipEarth, shipFree});

	auto qApi = make_query<UseCachedQuery>(wld) //
									.template all<SpaceShip>()
									.all(ecs::Pair(dockedTo, ecs::Var0))
									.template all<Planet>(ecs::QueryTermOptions{}.src(ecs::Var0))
									.var_name(ecs::Var0, "planet");

	CHECK(qApi.count() == 2);
	expect_exact_entities(qApi, {shipEarth, shipMars});

	qApi.set_var("planet", earth);
	CHECK(qApi.count() == 1);
	expect_exact_entities(qApi, {shipEarth});

	qApi.set_var(ecs::Var0, mars);
	CHECK(qApi.count() == 1);
	expect_exact_entities(qApi, {shipMars});

	qApi.clear_vars();
	CHECK(qApi.count() == 2);
	expect_exact_entities(qApi, {shipEarth, shipMars});

	if constexpr (UseCachedQuery) {
		auto qInterleavedA = wld.query()
														 .template all<SpaceShip>()
														 .all(ecs::Pair(dockedTo, ecs::Var0))
														 .template all<Planet>(ecs::QueryTermOptions{}.src(ecs::Var0));
		auto qInterleavedB = wld.query()
														 .template all<SpaceShip>()
														 .all(ecs::Pair(dockedTo, ecs::Var0))
														 .template all<Planet>(ecs::QueryTermOptions{}.src(ecs::Var0));

		qInterleavedA.set_var(ecs::Var0, earth);
		qInterleavedB.set_var(ecs::Var0, mars);
		CHECK(qInterleavedA.count() == 1);
		expect_exact_entities(qInterleavedA, {shipEarth});
		CHECK(qInterleavedB.count() == 1);
		expect_exact_entities(qInterleavedB, {shipMars});
		CHECK(qInterleavedA.count() == 1);
		expect_exact_entities(qInterleavedA, {shipEarth});
	}

	// Named var provided explicitly before parsing the expression.
	auto qExprNamed = make_query<UseCachedQuery>(wld)
												.var_name(ecs::Var0, "planet")
												.add("SpaceShip, (DockedTo, $planet), Planet($planet)");
	qExprNamed.set_var("planet", mars);
	CHECK(qExprNamed.count() == 1);
	expect_exact_entities(qExprNamed, {shipMars});

	// Expression-created variable names can be bound at runtime too.
	auto qExprAuto = make_query<UseCachedQuery>(wld).add("SpaceShip, (DockedTo, $p), Planet($p)");
	qExprAuto.set_var("p", earth);
	CHECK(qExprAuto.count() == 1);
	expect_exact_entities(qExprAuto, {shipEarth});
}

TEST_CASE("Query - runtime params") {
	SUBCASE("Cached query") {
		Test_Query_RuntimeParams<ecs::Query>();
	}
	SUBCASE("Non-cached query") {
		Test_Query_RuntimeParams<QueryUncached>();
	}
}

template <typename TQuery>
void Test_Query_Bytecode_Dump() {
	constexpr bool UseCachedQuery = use_cached_query_v<TQuery>;

	TestWorld twld;

	struct Level {
		uint32_t value;
	};
	struct ConnectedTo {};
	struct PlanetTag {};

	const auto level = wld.add<Level>().entity;
	const auto connectedTo = wld.add<ConnectedTo>().entity;

	const auto root = wld.add();
	const auto scene = wld.add();
	wld.child(scene, root);

	const auto entity = wld.add();
	wld.add<Position>(entity, {1.0f, 2.0f, 3.0f});
	wld.add(entity, {connectedTo, root});
	wld.add<PlanetTag>(root);

	auto q = make_query<UseCachedQuery>(wld) //
							 .template all<Position>()
							 .all(level, ecs::QueryTermOptions{}.src(scene).trav())
							 .all(ecs::Pair(connectedTo, ecs::Var0))
							 .template all<PlanetTag>(ecs::QueryTermOptions{}.src(ecs::Var0).trav_parent());

	const auto bytecode = q.bytecode();
	CHECK(!bytecode.empty());
	CHECK(bytecode.find("main_ops:") != BadIndex);
	CHECK(bytecode.find("ids_all: 1") != BadIndex);
	CHECK(bytecode.find("src_all: 1") != BadIndex);
	CHECK(bytecode.find("var_all: 2") != BadIndex);
	CHECK(bytecode.find("] up id=") != BadIndex);
	CHECK(bytecode.find("depth=1") != BadIndex);

	auto qDown = make_query<UseCachedQuery>(wld) //
									 .template all<Position>()
									 .all(level, ecs::QueryTermOptions{}.src(root).trav_self_down());
	const auto bytecodeDown = qDown.bytecode();
	CHECK(bytecodeDown.find("] down id=") != BadIndex);

	// Single OR term is canonicalized to AND.
	auto qOrOnlySingle = make_query<UseCachedQuery>(wld).template or_<PlanetTag>();
	const auto bytecodeOrOnlySingle = qOrOnlySingle.bytecode();
	CHECK(bytecodeOrOnlySingle.find("ids_all: 1") != BadIndex);
	CHECK(bytecodeOrOnlySingle.find("ids_or:") == BadIndex);

	auto qOrWithAllSingle = make_query<UseCachedQuery>(wld).template all<Position>().template or_<PlanetTag>();
	const auto bytecodeOrWithAllSingle = qOrWithAllSingle.bytecode();
	CHECK(bytecodeOrWithAllSingle.find("ids_all: 2") != BadIndex);
	CHECK(bytecodeOrWithAllSingle.find("ids_or:") == BadIndex);

	auto qOrOnlyMulti = make_query<UseCachedQuery>(wld).template or_<PlanetTag>().template or_<Position>();
	const auto bytecodeOrOnlyMulti = qOrOnlyMulti.bytecode();
	CHECK(bytecodeOrOnlyMulti.find("] or ") != BadIndex);

	auto qOrWithAllMulti =
			make_query<UseCachedQuery>(wld).template all<Position>().template or_<PlanetTag>().template or_<ConnectedTo>();
	const auto bytecodeOrWithAllMulti = qOrWithAllMulti.bytecode();
	CHECK(bytecodeOrWithAllMulti.find("] ora ") != BadIndex);

	// We do this just for code coverage.
	// Hide logging so it does not spam the results of unit testing.
	const auto logLevelBackup = util::g_logLevelMask;
	util::g_logLevelMask = 0;
	q.diag_bytecode();
	util::g_logLevelMask = logLevelBackup;
}

TEST_CASE("Query - bytecode dump") {
	SUBCASE("Cached query") {
		Test_Query_Bytecode_Dump<ecs::Query>();
	}
	SUBCASE("Non-cached query") {
		Test_Query_Bytecode_Dump<QueryUncached>();
	}
}

template <typename TQuery>
void Test_Query_Variable_Opcode_Paths() {
	constexpr bool UseCachedQuery = use_cached_query_v<TQuery>;

	struct Cable {};
	struct Device {};
	struct PowerNode {};
	struct ConnectedTo {};
	struct PoweredBy {};
	struct LinkedTo {};
	struct RoutedVia {};
	struct BlockedBy {};
	struct Marker {};

	// Single-variable ALL-only source-gated query should use the grouped ALL-only opcode.
	{
		TestWorld twld;
		const auto connectedTo = wld.add<ConnectedTo>().entity;
		const auto poweredBy = wld.add<PoweredBy>().entity;

		const auto devA = wld.add();
		const auto devB = wld.add();
		wld.add<Device>(devA);

		const auto cableGood = wld.add();
		wld.add<Cable>(cableGood);
		wld.add(cableGood, {connectedTo, devA});
		wld.add(cableGood, {poweredBy, devA});

		const auto cableBad = wld.add();
		wld.add<Cable>(cableBad);
		wld.add(cableBad, {connectedTo, devA});
		wld.add(cableBad, {poweredBy, devB});

		auto q = make_query<TQuery>(wld) //
								 .template all<Cable>()
								 .all(ecs::Pair(connectedTo, ecs::Var0))
								 .all(ecs::Pair(poweredBy, ecs::Var0))
								 .template all<Device>(ecs::QueryTermOptions{}.src(ecs::Var0));

		const auto bytecode = q.bytecode();
		CHECK(bytecode.find("] varf ") != BadIndex);
		CHECK(bytecode.find("var_exec: 1") != BadIndex);
		CHECK(bytecode.find("] search") != BadIndex);
		CHECK(bytecode.find("varp0:") != BadIndex);
		CHECK(bytecode.find("term_all_check") != BadIndex);
		CHECK(bytecode.find("term_all_bind") != BadIndex);
		CHECK(bytecode.find("search_begin_any") != BadIndex);
		CHECK(bytecode.find("search_maybe_finalize") != BadIndex);
		CHECK(q.count() == 1);
		expect_exact_entities(q, {cableGood});

		q.set_var(ecs::Var0, devA);
		CHECK(q.count() == 1);
		expect_exact_entities(q, {cableGood});

		q.set_var(ecs::Var0, devB);
		CHECK(q.count() == 0);
		expect_exact_entities(q, {});

		q.clear_vars();
		CHECK(q.count() == 1);
		expect_exact_entities(q, {cableGood});
	}

	// Single-variable ALL pair-intersection query should use the shared variable program opcode.
	{
		TestWorld twld;
		const auto connectedTo = wld.add<ConnectedTo>().entity;
		const auto linkedTo = wld.add<LinkedTo>().entity;
		const auto routedVia = wld.add<RoutedVia>().entity;

		const auto devA = wld.add();
		const auto devB = wld.add();
		const auto devC = wld.add();

		const auto cableGood = wld.add();
		wld.add<Cable>(cableGood);
		wld.add(cableGood, {connectedTo, devA});
		wld.add(cableGood, {linkedTo, devA});
		wld.add(cableGood, {routedVia, devA});

		const auto cableWrongA = wld.add();
		wld.add<Cable>(cableWrongA);
		wld.add(cableWrongA, {connectedTo, devA});
		wld.add(cableWrongA, {linkedTo, devB});
		wld.add(cableWrongA, {routedVia, devA});

		const auto cableWrongB = wld.add();
		wld.add<Cable>(cableWrongB);
		wld.add(cableWrongB, {connectedTo, devA});
		wld.add(cableWrongB, {linkedTo, devA});
		wld.add(cableWrongB, {routedVia, devC});

		auto q = make_query<TQuery>(wld) //
								 .template all<Cable>()
								 .all(ecs::Pair(connectedTo, ecs::Var0))
								 .all(ecs::Pair(linkedTo, ecs::Var0))
								 .all(ecs::Pair(routedVia, ecs::Var0));

		const auto bytecode = q.bytecode();
		CHECK(bytecode.find("] varf ") != BadIndex);
		CHECK(bytecode.find("var_exec: 1") != BadIndex);
		CHECK(bytecode.find("] search") != BadIndex);
		CHECK(bytecode.find("varp0:") != BadIndex);
		CHECK(bytecode.find("term_all_check") != BadIndex);
		CHECK(bytecode.find("term_all_bind") != BadIndex);
		CHECK(bytecode.find("search_begin_any") != BadIndex);
		CHECK(bytecode.find("search_maybe_finalize") != BadIndex);
		CHECK(q.count() == 1);
		expect_exact_entities(q, {cableGood});

		q.set_var(ecs::Var0, devA);
		CHECK(q.count() == 1);
		expect_exact_entities(q, {cableGood});

		q.set_var(ecs::Var0, devB);
		CHECK(q.count() == 0);
		expect_exact_entities(q, {});

		q.clear_vars();
		CHECK(q.count() == 1);
		expect_exact_entities(q, {cableGood});
	}

	// Two-variable ALL pair-intersection query should use the shared variable program opcode.
	{
		TestWorld twld;
		const auto connectedTo = wld.add<ConnectedTo>().entity;
		const auto poweredBy = wld.add<PoweredBy>().entity;
		const auto linkedTo = wld.add<LinkedTo>().entity;
		const auto routedVia = wld.add<RoutedVia>().entity;

		const auto devA = wld.add();
		const auto devB = wld.add();
		const auto pwrA = wld.add();
		const auto pwrB = wld.add();

		const auto cableGood = wld.add();
		wld.add<Cable>(cableGood);
		wld.add(cableGood, {connectedTo, devA});
		wld.add(cableGood, {linkedTo, devA});
		wld.add(cableGood, {poweredBy, pwrA});
		wld.add(cableGood, {routedVia, pwrA});

		const auto cableWrongVar0 = wld.add();
		wld.add<Cable>(cableWrongVar0);
		wld.add(cableWrongVar0, {connectedTo, devA});
		wld.add(cableWrongVar0, {linkedTo, devB});
		wld.add(cableWrongVar0, {poweredBy, pwrA});
		wld.add(cableWrongVar0, {routedVia, pwrA});

		const auto cableWrongVar1 = wld.add();
		wld.add<Cable>(cableWrongVar1);
		wld.add(cableWrongVar1, {connectedTo, devA});
		wld.add(cableWrongVar1, {linkedTo, devA});
		wld.add(cableWrongVar1, {poweredBy, pwrA});
		wld.add(cableWrongVar1, {routedVia, pwrB});

		auto q = make_query<UseCachedQuery>(wld) //
								 .template all<Cable>()
								 .all(ecs::Pair(connectedTo, ecs::Var0))
								 .all(ecs::Pair(poweredBy, ecs::Var1))
								 .all(ecs::Pair(linkedTo, ecs::Var0))
								 .all(ecs::Pair(routedVia, ecs::Var1));

		const auto bytecode = q.bytecode();
		CHECK(bytecode.find("] varf ") != BadIndex);
		CHECK(bytecode.find("var_exec: 1") != BadIndex);
		CHECK(bytecode.find("] search") != BadIndex);
		CHECK(bytecode.find("varp0:") != BadIndex);
		CHECK(bytecode.find("term_all_check") != BadIndex);
		CHECK(bytecode.find("term_all_bind") != BadIndex);
		CHECK(bytecode.find("search_begin_any") != BadIndex);
		CHECK(bytecode.find("search_maybe_finalize") != BadIndex);
		CHECK(q.count() == 1);
		expect_exact_entities(q, {cableGood});

		q.set_var(ecs::Var0, devA);
		q.set_var(ecs::Var1, pwrA);
		CHECK(q.count() == 1);
		expect_exact_entities(q, {cableGood});

		q.set_var(ecs::Var1, pwrB);
		CHECK(q.count() == 0);
		expect_exact_entities(q, {});

		q.clear_vars();
		CHECK(q.count() == 1);
		expect_exact_entities(q, {cableGood});
	}

	// Two-variable ALL-only source-gated groups should use the shared grouped program opcode.
	{
		TestWorld twld;
		const auto connectedTo = wld.add<ConnectedTo>().entity;
		const auto poweredBy = wld.add<PoweredBy>().entity;
		const auto linkedTo = wld.add<LinkedTo>().entity;

		const auto devA = wld.add();
		const auto devB = wld.add();
		const auto pwrA = wld.add();
		const auto pwrB = wld.add();
		wld.add<Device>(devA);
		wld.add<PowerNode>(pwrA);

		const auto cableGood = wld.add();
		wld.add<Cable>(cableGood);
		wld.add(cableGood, {connectedTo, devA});
		wld.add(cableGood, {linkedTo, devA});
		wld.add(cableGood, {poweredBy, pwrA});

		const auto cableWrongVar0 = wld.add();
		wld.add<Cable>(cableWrongVar0);
		wld.add(cableWrongVar0, {connectedTo, devA});
		wld.add(cableWrongVar0, {linkedTo, devB});
		wld.add(cableWrongVar0, {poweredBy, pwrA});

		const auto cableWrongVar1 = wld.add();
		wld.add<Cable>(cableWrongVar1);
		wld.add(cableWrongVar1, {connectedTo, devA});
		wld.add(cableWrongVar1, {linkedTo, devA});
		wld.add(cableWrongVar1, {poweredBy, pwrB});

		auto q = make_query<UseCachedQuery>(wld) //
								 .template all<Cable>()
								 .all(ecs::Pair(connectedTo, ecs::Var0))
								 .all(ecs::Pair(linkedTo, ecs::Var0))
								 .all(ecs::Pair(poweredBy, ecs::Var1))
								 .template all<Device>(ecs::QueryTermOptions{}.src(ecs::Var0))
								 .template all<PowerNode>(ecs::QueryTermOptions{}.src(ecs::Var1));

		const auto bytecode = q.bytecode();
		CHECK(bytecode.find("] varf ") != BadIndex);
		CHECK(bytecode.find("var_exec: 1") != BadIndex);
		CHECK(bytecode.find("] search") != BadIndex);
		CHECK(bytecode.find("varp0:") != BadIndex);
		CHECK(bytecode.find("term_all_check") != BadIndex);
		CHECK(bytecode.find("term_all_bind") != BadIndex);
		CHECK(bytecode.find("search_begin_any") != BadIndex);
		CHECK(bytecode.find("search_maybe_finalize") != BadIndex);
		CHECK(q.count() == 1);
		expect_exact_entities(q, {cableGood});

		q.set_var(ecs::Var0, devA);
		q.set_var(ecs::Var1, pwrA);
		CHECK(q.count() == 1);
		expect_exact_entities(q, {cableGood});

		q.set_var(ecs::Var1, pwrB);
		CHECK(q.count() == 0);
		expect_exact_entities(q, {});

		q.clear_vars();
		CHECK(q.count() == 1);
		expect_exact_entities(q, {cableGood});
	}

	// Coupled ALL-only multi-variable query should use the shared search program path.
	{
		TestWorld twld;
		const auto connectedTo = wld.add<ConnectedTo>().entity;
		const auto poweredBy = wld.add<PoweredBy>().entity;

		const auto devA = wld.add();
		const auto devB = wld.add();
		const auto pwrA = wld.add();
		const auto pwrB = wld.add();

		const auto cableGood = wld.add();
		wld.add<Cable>(cableGood);
		wld.add(cableGood, {connectedTo, devA});
		wld.add(cableGood, {poweredBy, pwrA});
		wld.add(cableGood, {devA, pwrA});

		const auto cableWrongCoupling = wld.add();
		wld.add<Cable>(cableWrongCoupling);
		wld.add(cableWrongCoupling, {connectedTo, devA});
		wld.add(cableWrongCoupling, {poweredBy, pwrA});
		wld.add(cableWrongCoupling, {devB, pwrA});

		const auto cableWrongTarget = wld.add();
		wld.add<Cable>(cableWrongTarget);
		wld.add(cableWrongTarget, {connectedTo, devA});
		wld.add(cableWrongTarget, {poweredBy, pwrB});
		wld.add(cableWrongTarget, {devA, pwrA});

		auto q = make_query<UseCachedQuery>(wld) //
								 .template all<Cable>()
								 .all(ecs::Pair(connectedTo, ecs::Var0))
								 .all(ecs::Pair(poweredBy, ecs::Var1))
								 .all(ecs::Pair(ecs::Var0, ecs::Var1));

		const auto bytecode = q.bytecode();
		CHECK(bytecode.find("] varf ") != BadIndex);
		CHECK(bytecode.find("var_exec: 1") != BadIndex);
		CHECK(bytecode.find("] search") != BadIndex);
		CHECK(bytecode.find("varp0:") != BadIndex);
		CHECK(bytecode.find("term_all_check") != BadIndex);
		CHECK(bytecode.find("term_all_bind") != BadIndex);
		CHECK(bytecode.find("search_begin_any") != BadIndex);
		CHECK(bytecode.find("search_maybe_finalize") != BadIndex);
		CHECK(q.count() == 1);
		expect_exact_entities(q, {cableGood});

		q.set_var(ecs::Var0, devA);
		q.set_var(ecs::Var1, pwrA);
		CHECK(q.count() == 1);
		expect_exact_entities(q, {cableGood});

		q.set_var(ecs::Var1, pwrB);
		CHECK(q.count() == 0);
		expect_exact_entities(q, {});

		q.clear_vars();
		CHECK(q.count() == 1);
		expect_exact_entities(q, {cableGood});
	}

	// Mixed multi-variable query with source traversal should use the shared search program path.
	{
		TestWorld twld;
		const auto connectedTo = wld.add<ConnectedTo>().entity;
		const auto linkedTo = wld.add<LinkedTo>().entity;
		const auto routedVia = wld.add<RoutedVia>().entity;

		const auto parentMarked = wld.add();
		const auto parentPlain = wld.add();
		wld.add<Marker>(parentMarked);

		const auto devMarked = wld.add();
		const auto devPlain = wld.add();
		wld.add(devMarked, ecs::Pair(ecs::ChildOf, parentMarked));
		wld.add(devPlain, ecs::Pair(ecs::ChildOf, parentPlain));

		const auto routeA = wld.add();
		const auto routeB = wld.add();

		const auto cableGood = wld.add();
		wld.add<Cable>(cableGood);
		wld.add(cableGood, {connectedTo, devMarked});
		wld.add(cableGood, {routedVia, routeA});
		wld.add(cableGood, {routeA, devMarked});

		const auto cableBadSource = wld.add();
		wld.add<Cable>(cableBadSource);
		wld.add(cableBadSource, {connectedTo, devPlain});
		wld.add(cableBadSource, {linkedTo, routeA});
		wld.add(cableBadSource, {routeA, devPlain});

		const auto cableBadCoupling = wld.add();
		wld.add<Cable>(cableBadCoupling);
		wld.add(cableBadCoupling, {connectedTo, devMarked});
		wld.add(cableBadCoupling, {linkedTo, routeB});
		wld.add(cableBadCoupling, {routeA, devMarked});

		auto q = make_query<UseCachedQuery>(wld) //
								 .template all<Cable>()
								 .all(ecs::Pair(connectedTo, ecs::Var0))
								 .all(ecs::Pair(ecs::Var1, ecs::Var0))
								 .template all<Marker>(ecs::QueryTermOptions{}.src(ecs::Var0).trav_parent())
								 .or_(ecs::Pair(routedVia, ecs::Var1))
								 .or_(ecs::Pair(linkedTo, ecs::Var1));

		const auto bytecode = q.bytecode();
		CHECK(bytecode.find("] varf ") != BadIndex);
		CHECK(bytecode.find("var_exec: 1") != BadIndex);
		CHECK(bytecode.find("] search") != BadIndex);
		CHECK(bytecode.find("varp0:") != BadIndex);
		CHECK(bytecode.find("term_all_check") != BadIndex);
		CHECK(bytecode.find("term_all_src_bind") != BadIndex);
		CHECK(bytecode.find("term_all_bind") != BadIndex);
		CHECK(bytecode.find("term_or_check") != BadIndex);
		CHECK(bytecode.find("term_or_bind") != BadIndex);
		CHECK(bytecode.find("search_begin_any") != BadIndex);
		CHECK(bytecode.find("search_all") != BadIndex);
		CHECK(bytecode.find("search_or") != BadIndex);
		CHECK(bytecode.find("search_other_or_bind") != BadIndex);
		CHECK(bytecode.find("search_maybe_finalize") != BadIndex);
		CHECK(q.count() == 1);
		expect_exact_entities(q, {cableGood});

		q.set_var(ecs::Var0, devMarked);
		q.set_var(ecs::Var1, routeA);
		CHECK(q.count() == 1);
		expect_exact_entities(q, {cableGood});

		q.set_var(ecs::Var0, devPlain);
		CHECK(q.count() == 0);
		expect_exact_entities(q, {});

		q.clear_vars();
		CHECK(q.count() == 1);
		expect_exact_entities(q, {cableGood});
	}

	// Single-variable ALL query with a down-only source anchor should use explicit down source binding.
	{
		TestWorld twld;
		const auto connectedTo = wld.add<ConnectedTo>().entity;

		const auto root = wld.add();
		const auto parent = wld.add();
		const auto leaf = wld.add();
		wld.child(parent, root);
		wld.child(leaf, parent);
		wld.add<Marker>(parent);

		const auto cableRoot = wld.add();
		wld.add<Cable>(cableRoot);
		wld.add(cableRoot, {connectedTo, root});

		const auto cableParent = wld.add();
		wld.add<Cable>(cableParent);
		wld.add(cableParent, {connectedTo, parent});

		const auto cableLeaf = wld.add();
		wld.add<Cable>(cableLeaf);
		wld.add(cableLeaf, {connectedTo, leaf});

		auto q = make_query<UseCachedQuery>(wld) //
								 .template all<Cable>()
								 .all(ecs::Pair(connectedTo, ecs::Var0))
								 .template all<Marker>(ecs::QueryTermOptions{}.src(ecs::Var0).trav_down());

		const auto bytecode = q.bytecode();
		CHECK(bytecode.find("] varf ") != BadIndex);
		CHECK(bytecode.find("var_exec: 1") != BadIndex);
		CHECK(bytecode.find("] search") != BadIndex);
		CHECK(bytecode.find("varp0:") != BadIndex);
		CHECK(bytecode.find("term_all_check") != BadIndex);
		CHECK(bytecode.find("term_all_src_bind") != BadIndex);
		CHECK(q.count() == 1);
		expect_exact_entities(q, {cableRoot});

		q.set_var(ecs::Var0, root);
		CHECK(q.count() == 1);
		expect_exact_entities(q, {cableRoot});

		q.set_var(ecs::Var0, parent);
		CHECK(q.count() == 0);
		expect_exact_entities(q, {});

		q.set_var(ecs::Var0, leaf);
		CHECK(q.count() == 0);
		expect_exact_entities(q, {});

		q.clear_vars();
		CHECK(q.count() == 1);
		expect_exact_entities(q, {cableRoot});
	}

	// Single-variable ALL query with an up+down source anchor should use explicit updown source binding.
	{
		TestWorld twld;
		const auto connectedTo = wld.add<ConnectedTo>().entity;

		const auto root = wld.add();
		const auto parent = wld.add();
		const auto leaf = wld.add();
		wld.child(parent, root);
		wld.child(leaf, parent);
		wld.add<Marker>(parent);

		const auto cableRoot = wld.add();
		wld.add<Cable>(cableRoot);
		wld.add(cableRoot, {connectedTo, root});

		const auto cableParent = wld.add();
		wld.add<Cable>(cableParent);
		wld.add(cableParent, {connectedTo, parent});

		const auto cableLeaf = wld.add();
		wld.add<Cable>(cableLeaf);
		wld.add(cableLeaf, {connectedTo, leaf});

		auto q = make_query<UseCachedQuery>(wld) //
								 .template all<Cable>()
								 .all(ecs::Pair(connectedTo, ecs::Var0))
								 .template all<Marker>(ecs::QueryTermOptions{}.src(ecs::Var0).trav_down().trav_kind(
										 ecs::QueryTravKind::Up | ecs::QueryTravKind::Down));

		const auto bytecode = q.bytecode();
		CHECK(bytecode.find("] varf ") != BadIndex);
		CHECK(bytecode.find("var_exec: 1") != BadIndex);
		CHECK(bytecode.find("] search") != BadIndex);
		CHECK(bytecode.find("varp0:") != BadIndex);
		CHECK(bytecode.find("term_all_check") != BadIndex);
		CHECK(bytecode.find("term_all_src_bind") != BadIndex);
		CHECK(q.count() == 2);
		expect_exact_entities(q, {cableRoot, cableLeaf});

		q.set_var(ecs::Var0, root);
		CHECK(q.count() == 1);
		expect_exact_entities(q, {cableRoot});

		q.set_var(ecs::Var0, parent);
		CHECK(q.count() == 0);
		expect_exact_entities(q, {});

		q.set_var(ecs::Var0, leaf);
		CHECK(q.count() == 1);
		expect_exact_entities(q, {cableLeaf});

		q.clear_vars();
		CHECK(q.count() == 2);
		expect_exact_entities(q, {cableRoot, cableLeaf});
	}

	// Single-variable OR query with a source-gated ALL anchor should use the shared variable program opcode.
	{
		TestWorld twld;
		const auto connectedTo = wld.add<ConnectedTo>().entity;
		const auto linkedTo = wld.add<LinkedTo>().entity;
		const auto routedVia = wld.add<RoutedVia>().entity;

		const auto devA = wld.add();
		const auto devB = wld.add();
		wld.add<Marker>(devA);

		const auto cableA = wld.add();
		wld.add<Cable>(cableA);
		wld.add(cableA, {connectedTo, devA});
		wld.add(cableA, {linkedTo, devB});
		wld.add(cableA, {routedVia, devB});

		const auto cableB = wld.add();
		wld.add<Cable>(cableB);
		wld.add(cableB, {connectedTo, devB});
		wld.add(cableB, {linkedTo, devA});
		wld.add(cableB, {routedVia, devB});

		auto q = make_query<UseCachedQuery>(wld) //
								 .template all<Cable>()
								 .template all<Marker>(ecs::QueryTermOptions{}.src(ecs::Var0))
								 .or_(ecs::Pair(connectedTo, ecs::Var0))
								 .or_(ecs::Pair(linkedTo, ecs::Var0))
								 .or_(ecs::Pair(routedVia, ecs::Var0));

		const auto bytecode = q.bytecode();
		CHECK(bytecode.find("] varf ") != BadIndex);
		CHECK(bytecode.find("var_exec: 1") != BadIndex);
		CHECK(bytecode.find("] search") != BadIndex);
		CHECK(bytecode.find("varp0:") != BadIndex);
		CHECK(bytecode.find("term_all_check") != BadIndex);
		CHECK(bytecode.find("term_all_src_bind") != BadIndex);
		CHECK(bytecode.find("term_all_bind") == BadIndex);
		CHECK(bytecode.find("term_or_check") != BadIndex);
		CHECK(bytecode.find("term_or_bind") != BadIndex);
		CHECK(bytecode.find("search_begin_any") != BadIndex);
		CHECK(bytecode.find("search_maybe_finalize") != BadIndex);
		CHECK(q.count() == 2);
		expect_exact_entities(q, {cableA, cableB});

		q.set_var(ecs::Var0, devA);
		CHECK(q.count() == 2);
		expect_exact_entities(q, {cableA, cableB});

		q.set_var(ecs::Var0, devB);
		CHECK(q.count() == 0);
		expect_exact_entities(q, {});

		q.clear_vars();
		CHECK(q.count() == 2);
		expect_exact_entities(q, {cableA, cableB});
	}

	// Single-variable OR query without a source-gated ALL anchor should stay on the shared single-variable program
	// path.
	{
		TestWorld twld;
		const auto connectedTo = wld.add<ConnectedTo>().entity;
		const auto linkedTo = wld.add<LinkedTo>().entity;

		const auto devA = wld.add();
		const auto devB = wld.add();

		const auto cableA = wld.add();
		wld.add<Cable>(cableA);
		wld.add(cableA, {connectedTo, devA});

		const auto cableB = wld.add();
		wld.add<Cable>(cableB);
		wld.add(cableB, {linkedTo, devB});

		const auto cableBoth = wld.add();
		wld.add<Cable>(cableBoth);
		wld.add(cableBoth, {connectedTo, devA});
		wld.add(cableBoth, {linkedTo, devA});

		auto q = make_query<UseCachedQuery>(wld) //
								 .template all<Cable>()
								 .or_(ecs::Pair(connectedTo, ecs::Var0))
								 .or_(ecs::Pair(linkedTo, ecs::Var0));

		const auto bytecode = q.bytecode();
		CHECK(bytecode.find("] varf ") != BadIndex);
		CHECK(bytecode.find("var_exec: 1") != BadIndex);
		CHECK(bytecode.find("] search") != BadIndex);
		CHECK(bytecode.find("varp0:") != BadIndex);
		CHECK(bytecode.find("term_or_check") != BadIndex);
		CHECK(bytecode.find("term_or_bind") != BadIndex);
		CHECK(bytecode.find("search_or") != BadIndex);
		CHECK(bytecode.find("search_other_or_bind") != BadIndex);
		CHECK(bytecode.find("term_all_check") == BadIndex);
		CHECK(bytecode.find("term_all_bind") == BadIndex);
		CHECK(bytecode.find("final_require_or") != BadIndex);
		CHECK(bytecode.find("final_or_check") != BadIndex);
		CHECK(q.count() == 3);
		expect_exact_entities(q, {cableA, cableB, cableBoth});

		q.set_var(ecs::Var0, devA);
		CHECK(q.count() == 2);
		expect_exact_entities(q, {cableA, cableBoth});

		q.clear_vars();
		CHECK(q.count() == 3);
		expect_exact_entities(q, {cableA, cableB, cableBoth});
	}

	// Single-variable pair mixed ALL/OR/NOT query should use the shared variable program opcode.
	{
		TestWorld twld;
		const auto connectedTo = wld.add<ConnectedTo>().entity;
		const auto linkedTo = wld.add<LinkedTo>().entity;
		const auto routedVia = wld.add<RoutedVia>().entity;
		const auto blockedBy = wld.add<BlockedBy>().entity;

		const auto devA = wld.add();
		const auto devB = wld.add();

		const auto cableGoodA = wld.add();
		wld.add<Cable>(cableGoodA);
		wld.add(cableGoodA, {connectedTo, devA});
		wld.add(cableGoodA, {linkedTo, devA});

		const auto cableGoodB = wld.add();
		wld.add<Cable>(cableGoodB);
		wld.add(cableGoodB, {connectedTo, devA});
		wld.add(cableGoodB, {routedVia, devA});

		const auto cableBadOr = wld.add();
		wld.add<Cable>(cableBadOr);
		wld.add(cableBadOr, {connectedTo, devA});
		wld.add(cableBadOr, {linkedTo, devB});
		wld.add(cableBadOr, {routedVia, devB});

		const auto cableBadNot = wld.add();
		wld.add<Cable>(cableBadNot);
		wld.add(cableBadNot, {connectedTo, devA});
		wld.add(cableBadNot, {linkedTo, devA});
		wld.add(cableBadNot, {blockedBy, devA});

		auto q = make_query<UseCachedQuery>(wld) //
								 .template all<Cable>()
								 .all(ecs::Pair(connectedTo, ecs::Var0))
								 .or_(ecs::Pair(linkedTo, ecs::Var0))
								 .or_(ecs::Pair(routedVia, ecs::Var0))
								 .no(ecs::Pair(blockedBy, ecs::Var0));

		const auto bytecode = q.bytecode();
		CHECK(bytecode.find("] varf ") != BadIndex);
		CHECK(bytecode.find("var_exec: 1") != BadIndex);
		CHECK(bytecode.find("] search") != BadIndex);
		CHECK(bytecode.find("varp0:") != BadIndex);
		CHECK(bytecode.find("term_all_check") != BadIndex);
		CHECK(bytecode.find("term_all_bind") != BadIndex);
		CHECK(bytecode.find("term_or_check") != BadIndex);
		CHECK(bytecode.find("term_or_bind") != BadIndex);
		CHECK(bytecode.find("final_not_check") != BadIndex);
		CHECK(bytecode.find("final_require_or") != BadIndex);
		CHECK(bytecode.find("final_or_check") != BadIndex);
		CHECK(bytecode.find("search_begin_any") != BadIndex);
		CHECK(bytecode.find("search_all") != BadIndex);
		CHECK(bytecode.find("search_or") != BadIndex);
		CHECK(bytecode.find("search_other_or_bind") != BadIndex);
		CHECK(bytecode.find("search_maybe_finalize") != BadIndex);
		CHECK(bytecode.find("final_success") != BadIndex);
		CHECK(q.count() == 2);
		expect_exact_entities(q, {cableGoodA, cableGoodB});

		q.set_var(ecs::Var0, devA);
		CHECK(q.count() == 2);
		expect_exact_entities(q, {cableGoodA, cableGoodB});

		q.set_var(ecs::Var0, devB);
		CHECK(q.count() == 0);
		expect_exact_entities(q, {});

		q.clear_vars();
		CHECK(q.count() == 2);
		expect_exact_entities(q, {cableGoodA, cableGoodB});
	}

	// Single-variable ANY query should emit split any-check / any-bind micro-ops.
	{
		TestWorld twld;
		const auto connectedTo = wld.add<ConnectedTo>().entity;
		const auto linkedTo = wld.add<LinkedTo>().entity;

		const auto devA = wld.add();
		const auto devB = wld.add();
		const auto devC = wld.add();

		const auto cableA = wld.add();
		wld.add<Cable>(cableA);
		wld.add(cableA, {connectedTo, devA});

		const auto cableB = wld.add();
		wld.add<Cable>(cableB);
		wld.add(cableB, {linkedTo, devB});

		auto q = make_query<UseCachedQuery>(wld) //
								 .template all<Cable>()
								 .any(ecs::Pair(connectedTo, ecs::Var0))
								 .any(ecs::Pair(linkedTo, ecs::Var0));

		const auto bytecode = q.bytecode();
		CHECK(bytecode.find("] varf ") != BadIndex);
		CHECK(bytecode.find("var_exec: 1") != BadIndex);
		CHECK(bytecode.find("] search") != BadIndex);
		CHECK(bytecode.find("varp0:") != BadIndex);
		CHECK(bytecode.find("term_any_check") != BadIndex);
		CHECK(bytecode.find("term_any_bind") != BadIndex);
		CHECK(bytecode.find("term_all_check") == BadIndex);
		CHECK(bytecode.find("term_all_bind") == BadIndex);
		CHECK(q.count() == 2);
		expect_exact_entities(q, {cableA, cableB});

		//! Runtime bindings must not turn optional ANY terms into row filters.
		q.set_var(ecs::Var0, devA);
		CHECK(q.count() == 2);
		expect_exact_entities(q, {cableA, cableB});

		q.set_var(ecs::Var0, devB);
		CHECK(q.count() == 2);
		expect_exact_entities(q, {cableA, cableB});

		q.set_var(ecs::Var0, devC);
		CHECK(q.count() == 2);
		expect_exact_entities(q, {cableA, cableB});

		q.clear_vars();
		CHECK(q.count() == 2);
		expect_exact_entities(q, {cableA, cableB});
	}
}

TEST_CASE("Query - variable opcode paths") {
	SUBCASE("Cached query") {
		Test_Query_Variable_Opcode_Paths<ecs::Query>();
	}
	SUBCASE("Non-cached query") {
		Test_Query_Variable_Opcode_Paths<QueryUncached>();
	}
}

template <typename TQuery>
void Test_Query_Variable_Opcode_Selection_IsStructural() {
	struct Cable {};
	struct ConnectedTo {};
	struct LinkedTo {};
	struct RoutedVia {};
	struct Marker {};

	struct CompileShape {
		util::str bytecode;
		uint64_t opSignature;
		uint32_t opCount;
	};

	auto build_shape = [&](uint32_t extraMarkerCnt) {
		TestWorld twld;
		const auto connectedTo = wld.add<ConnectedTo>().entity;
		const auto linkedTo = wld.add<LinkedTo>().entity;
		const auto routedVia = wld.add<RoutedVia>().entity;

		const auto devA = wld.add();
		const auto devB = wld.add();
		wld.add<Marker>(devA);
		for (uint32_t i = 0; i < extraMarkerCnt; ++i) {
			const auto extra = wld.add();
			wld.add<Marker>(extra);
		}

		const auto cableA = wld.add();
		wld.add<Cable>(cableA);
		wld.add(cableA, {connectedTo, devA});
		wld.add(cableA, {linkedTo, devB});
		wld.add(cableA, {routedVia, devB});

		const auto cableB = wld.add();
		wld.add<Cable>(cableB);
		wld.add(cableB, {connectedTo, devB});
		wld.add(cableB, {linkedTo, devA});
		wld.add(cableB, {routedVia, devB});

		auto q = make_query<TQuery>(wld) //
								 .template all<Cable>()
								 .template all<Marker>(ecs::QueryTermOptions{}.src(ecs::Var0))
								 .or_(ecs::Pair(connectedTo, ecs::Var0))
								 .or_(ecs::Pair(linkedTo, ecs::Var0))
								 .or_(ecs::Pair(routedVia, ecs::Var0));

		auto bytecode = q.bytecode();
		CHECK(bytecode.find("] varf ") != BadIndex);
		CHECK(bytecode.find("] search") != BadIndex);
		CHECK(bytecode.find("term_all_check") != BadIndex);
		CHECK(bytecode.find("term_all_src_bind") != BadIndex);
		CHECK(bytecode.find("term_all_bind") == BadIndex);
		CHECK(bytecode.find("term_or_check") != BadIndex);
		CHECK(bytecode.find("term_or_bind") != BadIndex);
		CHECK(q.count() == 2);
		auto& queryInfo = q.fetch();
		return CompileShape{bytecode, queryInfo.op_signature(), queryInfo.op_count()};
	};

	const auto shapeFew = build_shape(0);
	const auto shapeMany = build_shape(1024);

	CHECK(shapeFew.bytecode == shapeMany.bytecode);
	CHECK(shapeFew.opSignature == shapeMany.opSignature);
	CHECK(shapeFew.opCount == shapeMany.opCount);
}

TEST_CASE("Query - variable opcode selection is structural") {
	SUBCASE("Cached query") {
		Test_Query_Variable_Opcode_Selection_IsStructural<ecs::Query>();
	}
	SUBCASE("Non-cached query") {
		Test_Query_Variable_Opcode_Selection_IsStructural<QueryUncached>();
	}
}

template <typename TQuery>
void Test_Query_Variable_Program_Recompile() {
	constexpr bool UseCachedQuery = use_cached_query_v<TQuery>;

	struct Cable {};
	struct ConnectedTo {};
	struct LinkedTo {};
	struct RoutedVia {};
	struct Marker {};

	TestWorld twld;
	const auto connectedTo = wld.add<ConnectedTo>().entity;
	const auto linkedTo = wld.add<LinkedTo>().entity;
	const auto routedVia = wld.add<RoutedVia>().entity;

	const auto parentMarked = wld.add();
	const auto parentPlain = wld.add();
	wld.add<Marker>(parentMarked);

	const auto devMarked = wld.add();
	const auto devPlain = wld.add();
	wld.add(devMarked, ecs::Pair(ecs::ChildOf, parentMarked));
	wld.add(devPlain, ecs::Pair(ecs::ChildOf, parentPlain));

	const auto routeA = wld.add();
	const auto routeB = wld.add();

	const auto cableGood = wld.add();
	wld.add<Cable>(cableGood);
	wld.add(cableGood, {connectedTo, devMarked});
	wld.add(cableGood, {routedVia, routeA});
	wld.add(cableGood, {routeA, devMarked});

	const auto cableBadSource = wld.add();
	wld.add<Cable>(cableBadSource);
	wld.add(cableBadSource, {connectedTo, devPlain});
	wld.add(cableBadSource, {linkedTo, routeA});
	wld.add(cableBadSource, {routeA, devPlain});

	const auto cableBadCoupling = wld.add();
	wld.add<Cable>(cableBadCoupling);
	wld.add(cableBadCoupling, {connectedTo, devMarked});
	wld.add(cableBadCoupling, {linkedTo, routeB});
	wld.add(cableBadCoupling, {routeA, devMarked});

	auto q = make_query<UseCachedQuery>(wld) //
							 .template all<Cable>()
							 .all(ecs::Pair(connectedTo, ecs::Var0))
							 .all(ecs::Pair(ecs::Var1, ecs::Var0))
							 .template all<Marker>(ecs::QueryTermOptions{}.src(ecs::Var0).trav_parent())
							 .or_(ecs::Pair(routedVia, ecs::Var1))
							 .or_(ecs::Pair(linkedTo, ecs::Var1));

	const auto bytecodeBefore = q.bytecode();
	CHECK(bytecodeBefore.find("var_exec: 1") != BadIndex);
	CHECK(bytecodeBefore.find("term_all_src_bind") != BadIndex);
	CHECK(bytecodeBefore.find("search_begin_any") != BadIndex);
	CHECK(bytecodeBefore.find("search_other_or_bind") != BadIndex);
	CHECK(bytecodeBefore.find("search_maybe_finalize") != BadIndex);
	CHECK(q.count() == 1);
	expect_exact_entities(q, {cableGood});

	q.fetch().ctx().data.flags |= ecs::QueryCtx::QueryFlags::Recompile;
	CHECK(q.count() == 1);
	expect_exact_entities(q, {cableGood});
	const auto bytecodeAfter = q.bytecode();
	CHECK(bytecodeAfter == bytecodeBefore);

	q.set_var(ecs::Var0, devMarked);
	q.set_var(ecs::Var1, routeA);
	q.fetch().ctx().data.flags |= ecs::QueryCtx::QueryFlags::Recompile;
	CHECK(q.count() == 1);
	expect_exact_entities(q, {cableGood});

	q.set_var(ecs::Var0, devPlain);
	q.fetch().ctx().data.flags |= ecs::QueryCtx::QueryFlags::Recompile;
	CHECK(q.count() == 0);
	expect_exact_entities(q, {});
}

TEST_CASE("Query - variable program recompile") {
	SUBCASE("Cached query") {
		Test_Query_Variable_Program_Recompile<ecs::Query>();
	}
	SUBCASE("Non-cached query") {
		Test_Query_Variable_Program_Recompile<QueryUncached>();
	}
}

template <typename TQuery>
void Test_Query_SingleOr_CanonicalizedToAll() {
	constexpr bool UseCachedQuery = use_cached_query_v<TQuery>;

	auto collect_sorted = [](auto& query) {
		cnt::darr<ecs::Entity> out;
		query.each([&](ecs::Entity entity) {
			out.push_back(entity);
		});
		core::sort(out, [](ecs::Entity left, ecs::Entity right) {
			return left.id() < right.id();
		});
		return out;
	};

	TestWorld twld;
	struct A {};
	struct B {};

	const auto source = wld.add();
	wld.add<A>(source);

	const auto eA = wld.add();
	wld.add<A>(eA);

	const auto eB = wld.add();
	wld.add<B>(eB);
	(void)eB;

	// Single OR has required semantics and matches ALL.
	auto qOr = make_query<UseCachedQuery>(wld).template or_<A>();
	auto qAll = make_query<UseCachedQuery>(wld).template all<A>();
	CHECK(qOr.count() == qAll.count());
	const auto qOrEntities = collect_sorted(qOr);
	const auto qAllEntities = collect_sorted(qAll);
	CHECK(qOrEntities.size() == qAllEntities.size());
	GAIA_FOR((uint32_t)qOrEntities.size()) {
		CHECK(qOrEntities[i] == qAllEntities[i]);
	}

	// Source-based single OR is canonicalized in the same way.
	auto qOrSrc = make_query<UseCachedQuery>(wld).template or_<A>(ecs::QueryTermOptions{}.src(source));
	auto qAllSrc = make_query<UseCachedQuery>(wld).template all<A>(ecs::QueryTermOptions{}.src(source));
	CHECK(qOrSrc.count() == qAllSrc.count());
	const auto qOrSrcEntities = collect_sorted(qOrSrc);
	const auto qAllSrcEntities = collect_sorted(qAllSrc);
	CHECK(qOrSrcEntities.size() == qAllSrcEntities.size());
	GAIA_FOR((uint32_t)qOrSrcEntities.size()) {
		CHECK(qOrSrcEntities[i] == qAllSrcEntities[i]);
	}
}

TEST_CASE("Query - single or canonicalized to all") {
	SUBCASE("Cached query") {
		Test_Query_SingleOr_CanonicalizedToAll<ecs::Query>();
	}
	SUBCASE("Non-cached query") {
		Test_Query_SingleOr_CanonicalizedToAll<QueryUncached>();
	}
}

template <typename TQuery>
void Test_Query_String_Optional_Regression() {
	constexpr bool UseCachedQuery = use_cached_query_v<TQuery>;

	TestWorld twld;
	struct Fuel {};
	struct Velocity {};
	struct RigidBody {};

	const auto fuel = wld.add<Fuel>().entity;
	const auto player = wld.add();
	const auto other = wld.add();
	const auto noBody = wld.add();

	wld.add<Position>(player, {1.0f, 2.0f, 3.0f});
	wld.add<RigidBody>(player);
	wld.add(player, {fuel, player});

	wld.add<Position>(other, {4.0f, 5.0f, 6.0f});
	wld.add<RigidBody>(other);
	wld.add<Velocity>(other);
	wld.add(other, {fuel, player});

	wld.add<Position>(noBody, {7.0f, 8.0f, 9.0f});
	wld.add(noBody, {fuel, player});

	auto qExpr = make_query<UseCachedQuery>(wld).add("&Position, !Velocity, ?RigidBody, (Fuel,*)");
	auto qApi =
			make_query<UseCachedQuery>(wld).template all<Position&>().template no<Velocity>().template any<RigidBody>().all(
					ecs::Pair(fuel, ecs::All));

	CHECK(qExpr.count() == 2);
	CHECK(qApi.count() == 2);
	expect_exact_entities(qExpr, {player, noBody});
	expect_exact_entities(qApi, {player, noBody});

	// "?RigidBody" in string syntax must remain optional.
	const auto bytecode = qExpr.bytecode();
	CHECK(bytecode.find("ids_or:") == BadIndex);
	CHECK(bytecode.find("ids_all: 2") != BadIndex);
	CHECK(bytecode.find("ids_not: 1") != BadIndex);
}

TEST_CASE("Query - string optional regression") {
	SUBCASE("Cached query") {
		Test_Query_String_Optional_Regression<ecs::Query>();
	}
	SUBCASE("Non-cached query") {
		Test_Query_String_Optional_Regression<QueryUncached>();
	}
}

template <typename TQuery>
void Test_Query_Or_Dedup() {
	constexpr bool UseCachedQuery = use_cached_query_v<TQuery>;

	TestWorld twld;
	struct Marker {};
	struct A {};
	struct B {};

	const auto eBoth = wld.add();
	wld.add<Marker>(eBoth);
	wld.add<A>(eBoth);
	wld.add<B>(eBoth);

	auto qOrOnly = make_query<UseCachedQuery>(wld).template or_<A>().template or_<B>(); //
	CHECK(qOrOnly.count() == 1);
	expect_exact_entities(qOrOnly, {eBoth});

	auto qAllOr = make_query<UseCachedQuery>(wld).template all<Marker>().template or_<A>().template or_<B>();
	CHECK(qAllOr.count() == 1);
	expect_exact_entities(qAllOr, {eBoth});
}

TEST_CASE("Query - or dedup") {
	SUBCASE("Cached query") {
		Test_Query_Or_Dedup<ecs::Query>();
	}
	SUBCASE("Non-cached query") {
		Test_Query_Or_Dedup<QueryUncached>();
	}
}

template <typename TQuery>
void Test_Query_QueryResult_Complex() {
	const uint32_t N = 1'500;

	TestWorld twld;
	struct Data {
		Position p;
		Scale s;
	};
	cnt::map<ecs::Entity, Data> cmp;
	cnt::darr<ecs::Entity> ents;
	ents.reserve(N);

	auto create = [&](uint32_t i) {
		auto e = wld.add();

		auto b = wld.build(e);
		b.add<Position>().add<Scale>();
		if (i % 2 == 0)
			b.add<Something>();
		b.commit();

		auto p1 = Position{(float)i, (float)i, (float)i};
		auto s1 = Scale{(float)i * 2, (float)i * 2, (float)i * 2};

		auto s = wld.acc_mut(e);
		s.set<Position>(p1).set<Scale>(s1);
		if (i % 2 == 0)
			s.set<Something>({true});

		auto p0 = wld.get<Position>(e);
		CHECK(memcmp((void*)&p0, (void*)&p1, sizeof(p0)) == 0);
		cmp.try_emplace(e, Data{p1, s1});
	};

	GAIA_FOR(N) create(i);

	constexpr bool UseCachedQuery = use_cached_query_v<TQuery>;
	auto q1 = make_query<UseCachedQuery>(wld).template all<Position>();
	auto q2 = make_query<UseCachedQuery>(wld).template all<Rotation>();
	auto q3 = make_query<UseCachedQuery>(wld).template all<Position>().template all<Rotation>();
	auto q4 = make_query<UseCachedQuery>(wld).template all<Position>().template all<Scale>();
	auto q5 = make_query<UseCachedQuery>(wld).template all<Position>().template all<Scale>().template all<Something>();

	{
		ents.clear();
		q1.arr(ents);
		CHECK(ents.size() == N);
	}
	{
		cnt::darr<Position> arr;
		q1.arr(arr);
		CHECK(arr.size() == N);
		GAIA_EACH(arr) {
			const auto e = ents[i];
			const auto& v0 = arr[i];
			const auto& v1 = wld.get<Position>(e);
			CHECK(memcmp((const void*)&v0, (const void*)&v1, sizeof(v0)) == 0);
			CHECK(memcmp((const void*)&v0, (const void*)&cmp[e].p, sizeof(v0)) == 0);
		}
	}
	{
		const auto cnt = q1.count();
		CHECK(cnt > 0);

		const auto empty = q1.empty();
		CHECK(empty == false);

		uint32_t cnt2 = 0;
		q1.each([&]() {
			++cnt2;
		});
		CHECK(cnt2 == cnt);
	}

	{
		const auto cnt = q2.count();
		CHECK(cnt == 0);

		const auto empty = q2.empty();
		CHECK(empty == true);

		uint32_t cnt2 = 0;
		q2.each([&]() {
			++cnt2;
		});
		CHECK(cnt2 == cnt);
	}

	{
		const auto cnt = q3.count();
		CHECK(cnt == 0);

		const auto empty = q3.empty();
		CHECK(empty == true);

		uint32_t cnt3 = 0;
		q3.each([&]() {
			++cnt3;
		});
		CHECK(cnt3 == cnt);
	}

	{
		ents.clear();
		q4.arr(ents);
		CHECK(ents.size() == N);
	}
	{
		cnt::darr<Position> arr;
		q4.arr(arr);
		CHECK(arr.size() == N);
		GAIA_EACH(arr) {
			const auto e = ents[i];
			const auto& v0 = arr[i];
			const auto& v1 = wld.get<Position>(e);
			CHECK(memcmp((const void*)&v0, (const void*)&v1, sizeof(v0)) == 0);
			CHECK(memcmp((const void*)&v0, (const void*)&cmp[e].p, sizeof(v0)) == 0);
		}
	}
	{
		cnt::darr<Scale> arr;
		q4.arr(arr);
		CHECK(arr.size() == N);
		GAIA_EACH(arr) {
			const auto e = ents[i];
			const auto& v0 = arr[i];
			const auto& v1 = wld.get<Scale>(e);
			CHECK(memcmp((const void*)&v0, (const void*)&v1, sizeof(v0)) == 0);
			CHECK(memcmp((const void*)&v0, (const void*)&cmp[e].s, sizeof(v0)) == 0);
		}
	}
	{
		const auto cnt = q4.count();
		CHECK(cnt > 0);

		const auto empty = q4.empty();
		CHECK(empty == false);

		uint32_t cnt4 = 0;
		q4.each([&]() {
			++cnt4;
		});
		CHECK(cnt4 == cnt);
	}

	{
		ents.clear();
		q5.arr(ents);
		CHECK(ents.size() == N / 2);
	}
	{
		cnt::darr<Position> arr;
		q5.arr(arr);
		CHECK(arr.size() == ents.size());
		CHECK(arr.size() == N / 2);

		GAIA_EACH(arr) {
			const auto e = ents[i];
			const auto& v0 = arr[i];
			const auto& v1 = wld.get<Position>(e);
			CHECK(memcmp((const void*)&v0, (const void*)&v1, sizeof(v0)) == 0);
			CHECK(memcmp((const void*)&v0, (const void*)&cmp[e].p, sizeof(v0)) == 0);
		}
	}
	{
		cnt::darr<Scale> arr;
		q5.arr(arr);
		CHECK(arr.size() == N / 2);
		GAIA_EACH(arr) {
			const auto e = ents[i];
			const auto& v0 = arr[i];
			const auto& v1 = wld.get<Scale>(e);
			CHECK(memcmp((const void*)&v0, (const void*)&v1, sizeof(v0)) == 0);
			CHECK(memcmp((const void*)&v0, (const void*)&cmp[e].s, sizeof(v0)) == 0);
		}
	}
	{
		const auto cnt = q5.count();
		CHECK(cnt > 0);

		const auto empty = q5.empty();
		CHECK(empty == false);

		uint32_t cnt5 = 0;
		q5.each([&]() {
			++cnt5;
		});
		CHECK(cnt5 == cnt);
	}
}

TEST_CASE("Query - QueryResult complex") {
	SUBCASE("Cached query") {
		Test_Query_QueryResult_Complex<ecs::Query>();
	}
	SUBCASE("Non-cached query") {
		Test_Query_QueryResult_Complex<QueryUncached>();
	}
}
