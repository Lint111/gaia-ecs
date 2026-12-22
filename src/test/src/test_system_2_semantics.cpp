#include "test_common.h"
#define TestWorld SparseTestWorld

TEST_CASE("System - depth_order query order") {
	cnt::darr<ecs::Entity> order;
	TestWorld twld;

	auto root = wld.add();
	auto childA = wld.add();
	auto childB = wld.add();
	auto grandChild = wld.add();

	wld.child(childA, root);
	wld.child(childB, root);
	wld.child(grandChild, childA);

	wld.add<Position>(root, {0, 0, 0});
	wld.add<Position>(childA, {0, 0, 0});
	wld.add<Position>(childB, {0, 0, 0});
	wld.add<Position>(grandChild, {0, 0, 0});

	wld.system().all<Position>().depth_order(ecs::ChildOf).on_each([&](ecs::Entity entity, Position) {
		order.push_back(entity);
	});

	wld.update();

	CHECK(order.size() == 4);
	CHECK(order[0] == root);
	const bool secondIsChild = order[1] == childA || order[1] == childB;
	const bool thirdIsChild = order[2] == childA || order[2] == childB;
	CHECK(secondIsChild);
	CHECK(thirdIsChild);
	CHECK(order[1] != order[2]);
	CHECK(order[3] == grandChild);
}

TEST_CASE("System - world teardown drops cached query tracking before chunk destruction") {
	uint32_t runs = 0;

	{
		ecs::World world;

		auto entity = world.add();
		world.add<Position>(entity, {1, 2, 3});

		auto sysA = world.system().all<Position>().on_each([&](const Position&) {
			++runs;
		});
		auto sysB = world.system().all<Position>().on_each([](const Position&) {});

		world.add(sysB.entity(), {ecs::DependsOn, sysA.entity()});
		world.update();

		CHECK(runs == 1);
	}

	CHECK(runs == 1);
}

TEST_CASE("System - exec mode") {
	const uint32_t N = 10'000;

	std::mutex mtx;
	const ecs::Chunk* pPrevChunk = nullptr;
	uint32_t cnt0{};
	uint32_t cntChunks0{};
	uint32_t cnt1{};
	uint32_t cntChunks1{};

	TestWorld twld;

	auto create = [&]() {
		wld.build(wld.add()).add<Position>();
	};
	GAIA_FOR(N) create();

	auto s0 = wld.system() //
								.all<Position>() //
								.on_each([&](ecs::Iter& iter) {
									cnt0 += iter.size();
									cntChunks0 += (iter.chunk() != pPrevChunk);
									pPrevChunk = iter.chunk();
								})
								.mode(ecs::QueryExecType::Default);
	auto s1 = wld.system() //
								.all<Position>() //
								.on_each([&](ecs::Iter& iter) {
									std::scoped_lock lock(mtx);
									cnt1 += iter.size();
									cntChunks1 += (iter.chunk() != pPrevChunk);
									pPrevChunk = iter.chunk();
								});

	s0.exec();
	CHECK(cnt0 == N);
	CHECK(cntChunks0 > 1);

	pPrevChunk = nullptr;
	s1.mode(ecs::QueryExecType::Parallel).exec();
	CHECK(cnt0 == cnt1);
	CHECK(cntChunks0 == cntChunks1);

	pPrevChunk = nullptr;
	cnt1 = 0;
	cntChunks1 = 0;
	s1.mode(ecs::QueryExecType::ParallelEff).exec();
	CHECK(cnt0 == cnt1);
	CHECK(cntChunks0 == cntChunks1);

	pPrevChunk = nullptr;
	cnt1 = 0;
	cntChunks1 = 0;
	s1.mode(ecs::QueryExecType::ParallelPerf).exec();
	CHECK(cnt0 == cnt1);
	CHECK(cntChunks0 == cntChunks1);
}

TEST_CASE("System - is sugar matches semantic and direct Is terms") {
	TestWorld twld;

	auto animal = wld.add();
	auto mammal = wld.add();
	auto rabbit = wld.add();

	wld.as(mammal, animal);
	wld.as(rabbit, mammal);

	uint32_t semanticHits = 0;
	uint32_t directHits = 0;

	auto sysSemantic = wld.system().is(animal).on_each([&](ecs::Iter& it) {
		semanticHits += it.size();
	});

	auto sysDirect = wld.system().is(animal, ecs::QueryTermOptions{}.direct()).on_each([&](ecs::Iter& it) {
		directHits += it.size();
	});

	sysSemantic.exec();
	sysDirect.exec();

	CHECK(semanticHits == 3);
	CHECK(directHits == 1);
}

TEST_CASE("System - in sugar matches descendants but excludes the base entity") {
	TestWorld twld;

	auto animal = wld.add();
	auto mammal = wld.add();
	auto rabbit = wld.add();

	wld.as(mammal, animal);
	wld.as(rabbit, mammal);

	uint32_t hits = 0;

	auto sys = wld.system().in(animal).on_each([&](ecs::Iter& it) {
		hits += it.size();
	});

	sys.exec();

	CHECK(hits == 2);
}

TEST_CASE("System - prefabs are excluded by default and can be matched explicitly") {
	TestWorld twld;

	const auto prefab = wld.prefab();
	const auto entity = wld.add();

	wld.add<Position>(prefab, {1, 0, 0});
	wld.add<Position>(entity, {2, 0, 0});

	uint32_t defaultHits = 0;
	uint32_t prefabHits = 0;

	auto sysDefault = wld.system().all<Position>().on_each([&](ecs::Iter& it) {
		defaultHits += it.size();
	});
	auto sysMatchPrefab = wld.system().all<Position>().match_prefab().on_each([&](ecs::Iter& it) {
		prefabHits += it.size();
	});

	sysDefault.exec();
	sysMatchPrefab.exec();

	CHECK(defaultHits == 1);
	CHECK(prefabHits == 2);
}

TEST_CASE("System - inherited prefab component query writes local overrides") {
	TestWorld twld;

	const auto prefab = wld.prefab();
	const auto position = wld.add<Position>().entity;
	wld.add<Position>(prefab, {4, 0, 0});
	wld.add(position, ecs::Pair(ecs::OnInstantiate, ecs::Inherit));

	const auto instance = wld.instantiate(prefab);

	uint32_t hits = 0;
	auto sys = wld.system().all<Position&>().on_each([&](Position& pos) {
		++hits;
		pos.x += 2.0f;
	});

	sys.exec();

	CHECK(hits == 1);
	CHECK(wld.has_direct(instance, position));
	CHECK(wld.get<Position>(instance).x == doctest::Approx(6.0f));
	CHECK(wld.get<Position>(prefab).x == doctest::Approx(4.0f));
}

TEST_CASE("System - inherited Is component query writes local overrides") {
	TestWorld twld;

	const auto animal = wld.add();
	const auto rabbit = wld.add();
	const auto position = wld.add<Position>().entity;
	wld.add<Position>(animal, {4, 0, 0});
	wld.add(position, ecs::Pair(ecs::OnInstantiate, ecs::Inherit));
	wld.as(rabbit, animal);

	uint32_t hits = 0;
	auto sys = wld.system().all<Position&>().on_each([&](Position& pos) {
		++hits;
		pos.x += 2.0f;
	});

	sys.exec();

	CHECK(hits == 2);
	CHECK(wld.has_direct(rabbit, position));
	CHECK(wld.get<Position>(animal).x == doctest::Approx(6.0f));
	CHECK(wld.get<Position>(rabbit).x == doctest::Approx(8.0f));
}

TEST_CASE("System - inherited prefab sparse component query writes local overrides") {
	TestWorld twld;

	const auto prefab = wld.prefab();
	const auto position = wld.add<PositionSparse>().entity;
	wld.add<PositionSparse>(prefab, {4, 0, 0});
	wld.add(position, ecs::Pair(ecs::OnInstantiate, ecs::Inherit));

	const auto instance = wld.instantiate(prefab);

	uint32_t hits = 0;
	auto sys = wld.system().all<PositionSparse&>().on_each([&](PositionSparse& pos) {
		++hits;
		pos.x += 2.0f;
	});

	sys.exec();

	CHECK(hits == 1);
	CHECK(wld.has_direct(instance, position));
	CHECK(wld.get<PositionSparse>(instance).x == doctest::Approx(6.0f));
	CHECK(wld.get<PositionSparse>(prefab).x == doctest::Approx(4.0f));
}

TEST_CASE("System - inherited prefab Iter query term-indexed access") {
	TestWorld twld;

	const auto prefab = wld.prefab();
	const auto position = wld.add<Position>().entity;
	wld.add<Position>(prefab, {4, 0, 0});
	wld.add(position, ecs::Pair(ecs::OnInstantiate, ecs::Inherit));

	const auto instance = wld.instantiate(prefab);

	float xRead = 0.0f;
	auto sysRead = wld.system().all<Position>().on_each([&](ecs::Iter& it) {
		auto posView = it.view_any<Position>(0);
		GAIA_EACH(it) {
			xRead += posView[i].x;
		}
	});
	sysRead.exec();

	auto sysWrite = wld.system().all<Position&>().on_each([&](ecs::Iter& it) {
		auto posView = it.view_any_mut<Position>(0);
		GAIA_EACH(it) {
			posView[i].x += 3.0f;
		}
	});
	sysWrite.exec();

	CHECK(xRead == doctest::Approx(4.0f));
	CHECK(wld.has_direct(instance, position));
	CHECK(wld.get<Position>(instance).x == doctest::Approx(7.0f));
	CHECK(wld.get<Position>(prefab).x == doctest::Approx(4.0f));
}

TEST_CASE("System - inherited prefab Iter SoA query term-indexed access") {
	TestWorld twld;

	const auto prefab = wld.prefab();
	const auto position = wld.add<PositionSoA>().entity;
	wld.add<PositionSoA>(prefab, {4, 5, 6});
	wld.add(position, ecs::Pair(ecs::OnInstantiate, ecs::Inherit));

	const auto instance = wld.instantiate(prefab);

	float xRead = 0.0f;
	float zRead = 0.0f;
	auto sysRead = wld.system().all<PositionSoA>().on_each([&](ecs::Iter& it) {
		auto posView = it.view_any<PositionSoA>(0);
		auto xs = posView.template get<0>();
		auto zs = posView.template get<2>();
		GAIA_EACH(it) {
			xRead += xs[i];
			zRead += zs[i];
		}
	});
	sysRead.exec();

	auto sysWrite = wld.system().all<PositionSoA&>().on_each([&](ecs::Iter& it) {
		auto posView = it.view_any_mut<PositionSoA>(0);
		auto xs = posView.template set<0>();
		auto zs = posView.template set<2>();
		GAIA_EACH(it) {
			xs[i] = xs[i] + 2.0f;
			zs[i] = zs[i] + 3.0f;
		}
	});
	sysWrite.exec();

	CHECK(xRead == doctest::Approx(4.0f));
	CHECK(zRead == doctest::Approx(6.0f));

	CHECK(wld.has_direct(instance, position));
	const auto pos = wld.get<PositionSoA>(instance);
	CHECK(pos.x == doctest::Approx(6.0f));
	CHECK(pos.y == doctest::Approx(5.0f));
	CHECK(pos.z == doctest::Approx(9.0f));

	const auto prefabPos = wld.get<PositionSoA>(prefab);
	CHECK(prefabPos.x == doctest::Approx(4.0f));
	CHECK(prefabPos.y == doctest::Approx(5.0f));
	CHECK(prefabPos.z == doctest::Approx(6.0f));
}

TEST_CASE("System - typed is query") {
	TestWorld twld;

	auto animal = wld.add();
	auto mammal = wld.add();
	auto rabbit = wld.add();

	wld.as(mammal, animal);
	wld.as(rabbit, mammal);

	wld.add<Position>(animal, {4, 0, 0});
	wld.add<Position>(mammal, {1, 0, 0});
	wld.add<Position>(rabbit, {2, 0, 0});

	uint32_t semanticHits = 0;
	float semanticX = 0.0f;
	uint32_t directHits = 0;
	float directX = 0.0f;

	auto sysSemantic = wld.system().is(animal).all<Position>().on_each([&](const Position& pos) {
		++semanticHits;
		semanticX += pos.x;
	});

	auto sysDirect =
			wld.system().is(animal, ecs::QueryTermOptions{}.direct()).all<Position>().on_each([&](const Position& pos) {
				++directHits;
				directX += pos.x;
			});

	sysSemantic.exec();
	sysDirect.exec();

	CHECK(semanticHits == 3);
	CHECK(semanticX == doctest::Approx(7.0f));
	CHECK(directHits == 1);
	CHECK(directX == doctest::Approx(1.0f));
}

TEST_CASE("System - Iter is query term-indexed component access") {
	TestWorld twld;

	auto animal = wld.add();
	auto mammal = wld.add();
	auto rabbit = wld.add();

	wld.as(mammal, animal);
	wld.as(rabbit, mammal);

	wld.add<Position>(animal, {4, 0, 0});
	wld.add<Position>(mammal, {1, 0, 0});
	wld.add<Position>(rabbit, {2, 0, 0});

	float semanticX = 0.0f;
	float directX = 0.0f;

	auto sysSemantic = wld.system().is(animal).all<Position>().on_each([&](ecs::Iter& it) {
		auto posView = it.view_any<Position>(1);
		GAIA_EACH(it) {
			semanticX += posView[i].x;
		}
	});

	auto sysDirect =
			wld.system().is(animal, ecs::QueryTermOptions{}.direct()).all<Position>().on_each([&](ecs::Iter& it) {
				auto posView = it.view<Position>(1);
				GAIA_EACH(it) {
					directX += posView[i].x;
				}
			});

	sysSemantic.exec();
	sysDirect.exec();

	CHECK(semanticX == doctest::Approx(7.0f));
	CHECK(directX == doctest::Approx(1.0f));
}

TEST_CASE("System - DependsOn and semantic Is queries") {
	TestWorld twld;

	auto animal = wld.add();
	auto mammal = wld.add();
	auto rabbit = wld.add();

	wld.as(mammal, animal);
	wld.as(rabbit, mammal);

	wld.add<Position>(animal, {4, 0, 0});
	wld.add<Position>(mammal, {1, 0, 0});
	wld.add<Position>(rabbit, {2, 0, 0});

	uint32_t semanticHits = 0;
	bool directRanTooEarly = false;
	float directObservedX = 0.0f;

	auto sysSemantic = wld.system().is(animal).all<Position&>().on_each([&](Position& pos) {
		++semanticHits;
		pos.x += 10.0f;
	});

	auto sysDirect =
			wld.system().is(animal, ecs::QueryTermOptions{}.direct()).all<Position>().on_each([&](const Position& pos) {
				if (semanticHits != 3)
					directRanTooEarly = true;
				directObservedX += pos.x;
			});

	wld.add(sysSemantic.entity(), {ecs::DependsOn, sysDirect.entity()});
	wld.update();

	CHECK_FALSE(directRanTooEarly);
	CHECK(semanticHits == 3);
	CHECK(directObservedX == doctest::Approx(11.0f));
}

TEST_CASE("System - nested same-world Is query matcher scratch") {
	TestWorld twld;

	auto animal = wld.add();
	auto mammal = wld.add();
	auto rabbit = wld.add();

	wld.as(mammal, animal);
	wld.as(rabbit, mammal);

	wld.add<Position>(animal, {1, 0, 0});
	wld.add<Position>(mammal, {2, 0, 0});
	wld.add<Position>(rabbit, {3, 0, 0});

	uint32_t outerHits = 0;
	uint32_t nestedHits = 0;
	float nestedSum = 0.0f;

	wld.system().all<Position>().on_each([&](const Position&) {
		++outerHits;

		auto qNested = wld.query().all<Position>().is(animal);
		qNested.each([&](const Position& pos) {
			++nestedHits;
			nestedSum += pos.x;
		});
	});

	wld.update();

	CHECK(outerHits == 3);
	CHECK(nestedHits == 9);
	CHECK(nestedSum == doctest::Approx(18.0f));
}

TEST_CASE("System - deep semantic Is direct exec") {
	TestWorld twld;

	auto make_is_fanout = [](ecs::World& world, uint32_t branches, uint32_t depth) {
		auto root = world.add();
		for (uint32_t i = 0; i < branches; ++i) {
			auto curr = root;
			for (uint32_t j = 0; j < depth; ++j) {
				auto next = world.add();
				world.add(next, ecs::Pair(ecs::Is, curr));
				world.add<Position>(next, {(float)i, (float)j, (float)(i + j)});
				curr = next;
			}
		}
		return root;
	};

	auto root = make_is_fanout(wld, 1024, 8);
	uint64_t sum = 0;

	auto sys = wld.system().all<Position>().is(root).on_each([&](const Position& pos) {
		sum += (uint64_t)(pos.x + pos.y + pos.z);
	});

	sys.exec();

	CHECK(sum == 8437760ULL);
}

TEST_CASE("System - deep semantic Is after prior systems query each") {
	TestWorld twld;

	auto make_is_fanout = [](ecs::World& world, uint32_t branches, uint32_t depth) {
		auto root = world.add();
		for (uint32_t i = 0; i < branches; ++i) {
			auto curr = root;
			for (uint32_t j = 0; j < depth; ++j) {
				auto next = world.add();
				world.add(next, ecs::Pair(ecs::Is, curr));
				world.add<Position>(next, {(float)i, (float)j, (float)(i + j)});
				curr = next;
			}
		}
		return root;
	};

	auto root = make_is_fanout(wld, 1024, 8);
	uint64_t sum = 0;

	auto sys = wld.system().all<Position>().is(root).on_each([&](const Position& pos) {
		sum += (uint64_t)(pos.x + pos.y + pos.z);
	});

	wld.query().all(ecs::System).each([&](ecs::Entity) {});
	sys.exec();

	CHECK(sum == 8437760ULL);
}

TEST_CASE("Query - deep semantic Is after prior systems query each") {
	TestWorld twld;

	auto make_is_fanout = [](ecs::World& world, uint32_t branches, uint32_t depth) {
		auto root = world.add();
		for (uint32_t i = 0; i < branches; ++i) {
			auto curr = root;
			for (uint32_t j = 0; j < depth; ++j) {
				auto next = world.add();
				world.add(next, ecs::Pair(ecs::Is, curr));
				world.add<Position>(next, {(float)i, (float)j, (float)(i + j)});
				curr = next;
			}
		}
		return root;
	};

	auto root = make_is_fanout(wld, 1024, 8);
	uint64_t sum = 0;

	auto sys = wld.system().all<Position>().is(root).on_each([&](const Position&) {});
	(void)sys;

	wld.query().all(ecs::System).each([&](ecs::Entity) {});

	auto q = wld.query().all<Position>().is(root);
	q.each([&](const Position& pos) {
		sum += (uint64_t)(pos.x + pos.y + pos.z);
	});

	CHECK(sum == 8437760ULL);
}

TEST_CASE("System - deep semantic Is after prior direct Is rematch in another world") {
	auto make_is_fanout = [](ecs::World& world, uint32_t branches, uint32_t depth) {
		auto root = world.add();
		for (uint32_t i = 0; i < branches; ++i) {
			auto curr = root;
			for (uint32_t j = 0; j < depth; ++j) {
				auto next = world.add();
				world.add(next, ecs::Pair(ecs::Is, curr));
				world.add<Position>(next, {(float)i, (float)j, (float)(i + j)});
				curr = next;
			}
		}
		return root;
	};

	{
		TestWorld twld;
		auto root = make_is_fanout(wld, 1024, 8);
		auto q = wld.query().all<Position>().is(root, ecs::QueryTermOptions{}.direct());
		auto& qi = q.fetch();
		q.match_all(qi);
		CHECK(qi.cache_archetype_view().size() == 1);
	}

	{
		TestWorld twld;
		auto root = make_is_fanout(wld, 1024, 8);
		uint64_t sum = 0;

		wld.system().all<Position>().is(root).on_each([&](const Position& pos) {
			sum += (uint64_t)(pos.x + pos.y + pos.z);
		});

		wld.update();

		CHECK(sum == 8437760ULL);
	}
}

TEST_CASE("Observer - deep semantic Is matches_any after prior systems query each") {
	TestWorld twld;

	auto make_is_fanout = [](ecs::World& world, uint32_t branches, uint32_t depth, cnt::darr<ecs::Entity>& leaves) {
		auto root = world.add();
		for (uint32_t i = 0; i < branches; ++i) {
			auto curr = root;
			for (uint32_t j = 0; j < depth; ++j) {
				auto next = world.add();
				world.add(next, ecs::Pair(ecs::Is, curr));
				world.add<Position>(next, {(float)i, (float)j, (float)(i + j)});
				curr = next;
			}
			leaves.push_back(curr);
		}
		return root;
	};

	cnt::darr<ecs::Entity> leaves;
	auto root = make_is_fanout(wld, 512, 8, leaves);
	auto observerEntity = wld.observer().event(ecs::ObserverEvent::OnAdd).is(root).on_each([](ecs::Iter&) {}).entity();

	wld.query().all(ecs::System).each([&](ecs::Entity) {});

	auto& observerData = wld.observers().data(observerEntity);
	auto& observerQueryInfo = observerData.query.fetch();

	uint32_t matches = 0;
	for (const auto leaf: leaves) {
		const auto& ec = wld.fetch(leaf);
		matches += (uint32_t)observerData.query.matches_any(observerQueryInfo, *ec.pArchetype, ecs::EntitySpan{&leaf, 1});
	}

	CHECK(matches == leaves.size());
}

TEST_CASE("System - deep hierarchy skips disabled subtrees while preserving local enabled bits") {
	TestWorld twld;

	auto e = wld.add();
	wld.add<Position>(e, {0, 0, 0});

	const auto grpA = wld.add();
	const auto subGrpA1 = wld.add();
	const auto subGrpA2 = wld.add();
	const auto grpB = wld.add();
	const auto subGrpB = wld.add();
	const auto grpC = wld.add();
	const auto subGrpC = wld.add();

	wld.child(subGrpA1, grpA);
	wld.child(subGrpA2, grpA);
	wld.child(subGrpB, grpB);
	wld.child(subGrpC, grpC);

	uint32_t hits[9] = {};

	auto make_sys = [&](uint32_t idx, ecs::Entity parent) {
		auto sys = wld.system().all<Position>().on_each([&, idx](Position) {
			++hits[idx];
		});
		wld.child(sys.entity(), parent);
		return sys.entity();
	};

	const auto sys1 = make_sys(0, subGrpA1);
	const auto sys2 = make_sys(1, subGrpA1);
	const auto sys3 = make_sys(2, subGrpA1);
	const auto sys4 = make_sys(3, subGrpA2);
	const auto sys5A = make_sys(4, subGrpA2);
	const auto sys5B = make_sys(5, subGrpB);
	const auto sys6 = make_sys(6, subGrpB);
	const auto sys10 = make_sys(7, subGrpC);
	const auto sys11 = make_sys(8, subGrpC);

	auto clear_hits = [&]() {
		GAIA_FOR(9) {
			hits[i] = 0;
		}
	};

	auto check_hits = [&](const bool expected[9]) {
		GAIA_FOR(9) {
			CHECK(hits[i] == (expected[i] ? 1u : 0u));
		}
	};

	const bool allEnabled[9] = {true, true, true, true, true, true, true, true, true};
	const bool subGrpA1Disabled[9] = {false, false, false, true, true, true, true, true, true};
	const bool subGrpCDisabled[9] = {true, true, true, true, true, true, true, false, false};
	const bool grpCDisabled[9] = {true, true, true, true, true, true, true, false, false};
	const bool sys10Disabled[9] = {true, true, true, true, true, true, true, false, true};
	const bool grpADisabled[9] = {false, false, false, false, false, true, true, true, true};

	clear_hits();
	wld.update();
	check_hits(allEnabled);

	wld.enable(subGrpA1, false);
	CHECK_FALSE(wld.enabled(subGrpA1));
	CHECK(wld.enabled(sys1));
	CHECK(wld.enabled(sys2));
	CHECK(wld.enabled(sys3));
	clear_hits();
	wld.update();
	check_hits(subGrpA1Disabled);

	wld.enable(subGrpA1, true);
	wld.enable(subGrpC, false);
	CHECK_FALSE(wld.enabled(subGrpC));
	CHECK(wld.enabled(sys10));
	CHECK(wld.enabled(sys11));
	clear_hits();
	wld.update();
	check_hits(subGrpCDisabled);

	wld.enable(subGrpC, true);
	wld.enable(grpC, false);
	CHECK_FALSE(wld.enabled(grpC));
	CHECK(wld.enabled(subGrpC));
	CHECK(wld.enabled(sys10));
	CHECK(wld.enabled(sys11));
	clear_hits();
	wld.update();
	check_hits(grpCDisabled);

	wld.enable(grpC, true);
	wld.enable(sys10, false);
	CHECK_FALSE(wld.enabled(sys10));
	CHECK(wld.enabled(sys11));
	clear_hits();
	wld.update();
	check_hits(sys10Disabled);

	wld.enable(sys10, true);
	wld.enable(grpA, false);
	CHECK_FALSE(wld.enabled(grpA));
	CHECK(wld.enabled(subGrpA1));
	CHECK(wld.enabled(subGrpA2));
	CHECK(wld.enabled(sys1));
	CHECK(wld.enabled(sys4));
	clear_hits();
	wld.update();
	check_hits(grpADisabled);

	(void)sys1;
	(void)sys2;
	(void)sys3;
	(void)sys4;
	(void)sys5A;
	(void)sys5B;
	(void)sys6;
	(void)sys10;
	(void)sys11;
}

TEST_CASE("System - cached direct-source query ignores recycled source ids") {
	TestWorld twld;

	const auto source = wld.add();
	wld.add<Acceleration>(source, {1.0f, 2.0f, 3.0f});

	const auto entity = wld.add();
	wld.add<Position>(entity, {4.0f, 5.0f, 6.0f});

	uint32_t hits = 0;
	cnt::darr<ecs::Entity> matched;
	wld.system().all<Position>().all<Acceleration>(ecs::QueryTermOptions{}.src(source)).on_each([&](ecs::Iter& it) {
		auto entities = it.view<ecs::Entity>();
		GAIA_EACH(it) {
			++hits;
			matched.push_back(entities[i]);
		}
	});

	wld.update();
	CHECK(hits == 1);
	CHECK(matched.size() == 1);
	if (matched.size() == 1)
		CHECK(matched[0] == entity);

	hits = 0;
	matched.clear();

	wld.del(source);
	wld.update();
	CHECK(hits == 0);
	CHECK(matched.empty());

	ecs::Entity recycled = ecs::EntityBad;
	for (uint32_t i = 0; i < 256 && recycled == ecs::EntityBad; ++i) {
		const auto candidate = wld.add();
		if (candidate.id() == source.id())
			recycled = candidate;
	}
	CHECK(recycled != ecs::EntityBad);
	if (recycled != ecs::EntityBad)
		CHECK(recycled.gen() != source.gen());
	if (recycled != ecs::EntityBad)
		wld.add<Acceleration>(recycled, {7.0f, 8.0f, 9.0f});

	hits = 0;
	matched.clear();
	wld.update();
	CHECK(hits == 0);
	CHECK(matched.empty());
}

TEST_CASE("System - direct source or term tracks source changes") {
	TestWorld twld;

	const auto source = wld.add();
	const auto entity = wld.add();
	wld.add<Position>(entity, {1.0f, 2.0f, 3.0f});

	uint32_t hits = 0;
	cnt::darr<ecs::Entity> matched;
	wld.system().all<Position>().or_<Acceleration>(ecs::QueryTermOptions{}.src(source)).on_each([&](ecs::Iter& it) {
		auto entities = it.view<ecs::Entity>();
		GAIA_EACH(it) {
			++hits;
			matched.push_back(entities[i]);
		}
	});

	wld.update();
	CHECK(hits == 0);
	CHECK(matched.empty());

	wld.add<Acceleration>(source, {4.0f, 5.0f, 6.0f});
	wld.update();
	CHECK(hits == 1);
	CHECK(matched.size() == 1);
	if (matched.size() == 1)
		CHECK(matched[0] == entity);

	hits = 0;
	matched.clear();
	wld.del<Acceleration>(source);
	wld.update();
	CHECK(hits == 0);
	CHECK(matched.empty());
}

TEST_CASE("System - semantic Is cached runs refresh after descendant changes") {
	TestWorld twld;

	const auto root = wld.add();
	const auto child = wld.add();
	wld.as(child, root);
	wld.add<Position>(child, {1.0f, 0.0f, 0.0f});

	uint32_t hits = 0;
	float sum = 0.0f;
	auto sys = wld.system().all<Position>().is(root).on_each([&](const Position& pos) {
		++hits;
		sum += pos.x;
	});

	auto run_system = [&]() {
		hits = 0;
		sum = 0.0f;
		sys.exec();
		return std::pair{hits, sum};
	};

	auto [hitsInitial, sumInitial] = run_system();
	CHECK(hitsInitial == 1);
	CHECK(sumInitial == doctest::Approx(1.0f));

	auto [hitsCached, sumCached] = run_system();
	CHECK(hitsCached == 1);
	CHECK(sumCached == doctest::Approx(1.0f));

	const auto grandchild = wld.add();
	wld.as(grandchild, child);
	wld.add<Position>(grandchild, {2.0f, 0.0f, 0.0f});

	auto [hitsAdded, sumAdded] = run_system();
	CHECK(hitsAdded == 2);
	CHECK(sumAdded == doctest::Approx(3.0f));

	wld.del<Position>(child);

	auto [hitsRemoved, sumRemoved] = run_system();
	CHECK(hitsRemoved == 1);
	CHECK(sumRemoved == doctest::Approx(2.0f));
}

TEST_CASE("System - transitive DependsOn ordering holds across empty phases") {
	TestWorld twld;
	const auto e = wld.add();
	wld.add<Position>(e, {0.0f, 0.0f, 0.0f});

	// Create PhaseC first so entity-id tie-breaking would invert PhaseA -> PhaseB -> PhaseC.
	const auto phaseC = wld.add();
	const auto phaseB = wld.add();
	const auto phaseD = wld.add();
	const auto phaseA = wld.add();

	wld.add(phaseA, {ecs::DependsOn, phaseB});
	wld.add(phaseB, {ecs::DependsOn, phaseD});
	wld.add(phaseD, {ecs::DependsOn, phaseC});

	cnt::darr<char> order;
	wld.system().phase(phaseA).all<Position>().on_each([&](Position) {
		order.push_back('A');
	});
	wld.system().phase(phaseC).all<Position>().on_each([&](Position) {
		order.push_back('C');
	});

	wld.systems_run();
	CHECK(order.size() == 2);
	if (order.size() == 2) {
		CHECK(order[0] == 'A');
		CHECK(order[1] == 'C');
	}

	// A phase whose systems are all disabled acts like an empty phase for transitive ordering.
	auto sysB = wld.system().phase(phaseB).all<Position>().on_each([&](Position) {
		order.push_back('B');
	});
	wld.enable(sysB.entity(), false);
	order.clear();
	wld.systems_run();
	CHECK(order.size() == 2);
	if (order.size() == 2) {
		CHECK(order[0] == 'A');
		CHECK(order[1] == 'C');
	}

	// Cycles passing through empty phases must terminate deterministically.
	wld.add(phaseD, {ecs::DependsOn, phaseA});
	order.clear();
	wld.systems_run();
	CHECK(order.size() == 2);
}

TEST_CASE("System - transitive DependsOn ordering holds across disabled systems") {
	SUBCASE("unphased serial and parallel systems") {
		for (const auto mode: {ecs::QueryExecType::Default, ecs::QueryExecType::Parallel}) {
			TestWorld twld;
			const auto e = wld.add();
			wld.add<Position>(e, {0.0f, 0.0f, 0.0f});

			// Create S3 first so entity-id order would put S3 before S1 without transitive edges.
			cnt::darr<uint32_t> order;
			auto s3 = wld.system().all<Position>().mode(mode).on_each([&](Position) {
				order.push_back(3);
			});
			auto s2a = wld.system().all<Position>().mode(mode).on_each([&](Position) {
				order.push_back(21);
			});
			auto s2b = wld.system().all<Position>().mode(mode).on_each([&](Position) {
				order.push_back(22);
			});
			auto s1 = wld.system().all<Position>().mode(mode).on_each([&](Position) {
				order.push_back(1);
			});

			wld.add(s1.entity(), {ecs::DependsOn, s2a.entity()});
			wld.add(s1.entity(), {ecs::DependsOn, s2b.entity()});
			wld.add(s2a.entity(), {ecs::DependsOn, s3.entity()});
			wld.add(s2b.entity(), {ecs::DependsOn, s3.entity()});
			wld.enable(s2a.entity(), false);
			wld.enable(s2b.entity(), false);

			wld.systems_run();
			CHECK(order.size() == 2);
			if (order.size() == 2) {
				CHECK(order[0] == 1);
				CHECK(order[1] == 3);
			}

			// Cycles through disabled systems remain safe and deterministic.
			wld.add(s2a.entity(), {ecs::DependsOn, s1.entity()});
			order.clear();
			wld.systems_run();
			CHECK(order.size() == 2);
		}
	}

	SUBCASE("phased systems via systems_run() and systems_run(phase)") {
		TestWorld twld;
		const auto e = wld.add();
		wld.add<Position>(e, {0.0f, 0.0f, 0.0f});

		const auto phase = wld.add();
		const auto otherPhase = wld.add();
		wld.add(phase, {ecs::DependsOn, otherPhase});

		cnt::darr<uint32_t> order;
		auto s3 = wld.system().phase(phase).all<Position>().on_each([&](Position) {
			order.push_back(3);
		});
		auto s2 = wld.system().phase(phase).all<Position>().on_each([&](Position) {
			order.push_back(2);
		});
		auto s1 = wld.system().phase(phase).all<Position>().on_each([&](Position) {
			order.push_back(1);
		});
		auto sOther = wld.system().phase(otherPhase).all<Position>().on_each([&](Position) {
			order.push_back(9);
		});

		wld.add(s1.entity(), {ecs::DependsOn, s2.entity()});
		wld.add(s2.entity(), {ecs::DependsOn, s3.entity()});
		wld.enable(s2.entity(), false);

		// Also verify disabled cross-phase systems do not bridge intra-phase ordering.
		auto p3 = wld.system().phase(phase).all<Position>().on_each([&](Position) {
			order.push_back(30);
		});
		auto pCross = wld.system().phase(otherPhase).all<Position>().on_each([&](Position) {
			order.push_back(20);
		});
		auto p1 = wld.system().phase(phase).all<Position>().on_each([&](Position) {
			order.push_back(10);
		});
		wld.add(p1.entity(), {ecs::DependsOn, pCross.entity()});
		wld.add(pCross.entity(), {ecs::DependsOn, p3.entity()});
		wld.enable(pCross.entity(), false);
		wld.enable(sOther.entity(), false);

		wld.systems_run(phase);
		CHECK(order.size() == 4);
		if (order.size() == 4) {
			CHECK(order[0] == 1);
			CHECK(order[1] == 3);
			CHECK(order[2] == 30);
			CHECK(order[3] == 10);
		}

		order.clear();
		wld.systems_run();
		CHECK(order.size() == 4);
		if (order.size() == 4) {
			CHECK(order[0] == 1);
			CHECK(order[1] == 3);
			CHECK(order[2] == 30);
			CHECK(order[3] == 10);
		}
	}
}

TEST_CASE("Query - each_entity respects row constraints") {
	struct FilterTag {};
	TestWorld twld;
	(void)wld.add<FilterTag>(ecs::DontFragment);

	const auto eEnabled = wld.add();
	const auto eDisabled = wld.add();
	wld.add<Position>(eEnabled, {1.0f, 0.0f, 0.0f});
	wld.add<Position>(eDisabled, {2.0f, 0.0f, 0.0f});
	wld.add<FilterTag>(eEnabled);
	wld.add<FilterTag>(eDisabled);
	wld.enable(eDisabled, false);

	auto collect = [](void* pCtx, ecs::Entity entity) {
		static_cast<cnt::darr<ecs::Entity>*>(pCtx)->push_back(entity);
	};

	{
		cnt::darr<ecs::Entity> visited;
		auto q = wld.query().all<Position>();
		q.each_entity(&visited, collect, ecs::Constraints::EnabledOnly);
		CHECK(visited.size() == 1);
		if (visited.size() == 1)
			CHECK(visited[0] == eEnabled);

		visited.clear();
		q.each_entity(&visited, collect, ecs::Constraints::AcceptAll);
		CHECK(visited.size() == 2);
		CHECK(core::has(visited, eEnabled));
		CHECK(core::has(visited, eDisabled));
	}

	{
		cnt::darr<ecs::Entity> visited;
		auto q = wld.query().all<Position>().all<FilterTag>();
		q.each_entity(&visited, collect, ecs::Constraints::EnabledOnly);
		CHECK(visited.size() == 1);
		if (visited.size() == 1)
			CHECK(visited[0] == eEnabled);

		visited.clear();
		q.each_entity(&visited, collect, ecs::Constraints::AcceptAll);
		CHECK(visited.size() == 2);
		CHECK(core::has(visited, eEnabled));
		CHECK(core::has(visited, eDisabled));
	}
}

TEST_CASE("Query - conflicts_with accounts for sort_by chunk mutations and exclusions") {
	struct TagA {};
	struct TagB {};
	struct DfTagA {};
	struct DfTagB {};

	TestWorld twld;
	(void)wld.add<TagA>();
	(void)wld.add<TagB>();
	const auto dfTagA = wld.add<DfTagA>().entity;
	const auto dfTagB = wld.add<DfTagB>().entity;
	wld.add(dfTagA, ecs::DontFragment);
	wld.add(dfTagB, ecs::DontFragment);

	const auto sortAsc = []([[maybe_unused]] const ecs::World& world, const void* lhs, const void* rhs) {
		const auto& a = *static_cast<const Position*>(lhs);
		const auto& b = *static_cast<const Position*>(rhs);
		return (a.x < b.x) ? -1 : ((a.x > b.x) ? 1 : 0);
	};
	const auto sortDesc = []([[maybe_unused]] const ecs::World& world, const void* lhs, const void* rhs) {
		const auto& a = *static_cast<const Position*>(lhs);
		const auto& b = *static_cast<const Position*>(rhs);
		return (a.x > b.x) ? -1 : ((a.x < b.x) ? 1 : 0);
	};

	auto qSortAsc = wld.query().all<Position>().sort_by<Position>(sortAsc);
	auto qSortDesc = wld.query().all<Position>().sort_by<Position>(sortDesc);
	auto qReadVel = wld.query().all<const Acceleration>();

	CHECK(qSortAsc.conflicts_with(qSortDesc));
	CHECK(qSortDesc.conflicts_with(qSortAsc));
	CHECK(qSortAsc.conflicts_for_visibility(qSortDesc));
	CHECK(qSortDesc.conflicts_for_visibility(qSortAsc));
	CHECK_FALSE(qSortAsc.can_run_parallel(qSortDesc));

	CHECK(qSortAsc.conflicts_with(qReadVel));
	CHECK(qReadVel.conflicts_with(qSortAsc));
	CHECK(qSortAsc.conflicts_for_visibility(qReadVel));
	CHECK(qReadVel.conflicts_for_visibility(qSortAsc));

	// Provably archetype-disjoint queries (fragmenting All vs semantic Not) do not conflict.
	auto qSortTagA = wld.query().all<Position>().all<TagA>().no<TagB>().sort_by<Position>(sortAsc);
	auto qSortTagB = wld.query().all<Position>().all<TagB>().sort_by<Position>(sortDesc);
	CHECK_FALSE(qSortTagA.conflicts_with(qSortTagB));
	CHECK_FALSE(qSortTagB.conflicts_with(qSortTagA));
	CHECK_FALSE(qSortTagA.conflicts_for_visibility(qSortTagB));
	CHECK_FALSE(qSortTagB.conflicts_for_visibility(qSortTagA));
	CHECK(qSortTagA.can_run_parallel(qSortTagB));

	// Prefab vs non-MatchPrefab queries are archetype-disjoint.
	auto qSortPrefab = wld.query().all<Position>().all(ecs::Prefab).match_prefab().sort_by<Position>(sortAsc);
	CHECK_FALSE(qSortPrefab.conflicts_with(qSortDesc));
	CHECK_FALSE(qSortDesc.conflicts_with(qSortPrefab));
	CHECK_FALSE(qSortPrefab.conflicts_for_visibility(qSortDesc));

	// DontFragment exclusions do not isolate archetypes: both share {Position} chunks.
	auto qSortDfA = wld.query().all<Position>().all(dfTagA).no(dfTagB).sort_by<Position>(sortAsc);
	auto qSortDfB = wld.query().all<Position>().all(dfTagB).sort_by<Position>(sortDesc);
	CHECK(qSortDfA.conflicts_with(qSortDfB));
	CHECK(qSortDfB.conflicts_with(qSortDfA));
	CHECK(qSortDfA.conflicts_for_visibility(qSortDfB));

	// Alternating execution of conflicting sorted queries invalidates stale sort state on shared archetypes.
	for (const float x: {3.0f, 1.0f, 4.0f, 2.0f}) {
		const auto e = wld.add();
		wld.add<Position>(e, {x, 0.0f, 0.0f});
	}

	auto collectXs = [](ecs::Query& q, cnt::darr<float>& out) {
		out.clear();
		q.each([&](const Position& p) {
			out.push_back(p.x);
		});
	};

	cnt::darr<float> xs;
	collectXs(qSortAsc, xs);
	CHECK(xs.size() == 4U);
	if (xs.size() == 4U) {
		CHECK(xs[0] == doctest::Approx(1.0f));
		CHECK(xs[1] == doctest::Approx(2.0f));
		CHECK(xs[2] == doctest::Approx(3.0f));
		CHECK(xs[3] == doctest::Approx(4.0f));
	}

	collectXs(qSortDesc, xs);
	CHECK(xs.size() == 4U);
	if (xs.size() == 4U) {
		CHECK(xs[0] == doctest::Approx(4.0f));
		CHECK(xs[1] == doctest::Approx(3.0f));
		CHECK(xs[2] == doctest::Approx(2.0f));
		CHECK(xs[3] == doctest::Approx(1.0f));
	}

	collectXs(qSortAsc, xs);
	CHECK(xs.size() == 4U);
	if (xs.size() == 4U) {
		CHECK(xs[0] == doctest::Approx(1.0f));
		CHECK(xs[1] == doctest::Approx(2.0f));
		CHECK(xs[2] == doctest::Approx(3.0f));
		CHECK(xs[3] == doctest::Approx(4.0f));
	}
}

TEST_CASE("System - memoized depth, Kahn min-heap, cycle safety, and predecessor-aware batching") {
	// 1. Deep 24-layer diamond DAG runs in linear time and preserves strict layer order.
	{
		TestWorld twld;
		const auto e = wld.add();
		wld.add<Position>(e, {1.0f, 2.0f, 3.0f});

		cnt::darr<uint32_t> visitedLayers;
		ecs::Entity prevA = ecs::EntityBad;
		ecs::Entity prevB = ecs::EntityBad;
		constexpr uint32_t Layers = 24U;
		GAIA_FOR(Layers) {
			const uint32_t layer = i;
			const auto sA = wld.system()
													.all<Position>()
													.on_each([&, layer](const Position&) {
														visitedLayers.push_back(layer);
													})
													.entity();
			const auto sB = wld.system()
													.all<Position>()
													.on_each([&, layer](const Position&) {
														visitedLayers.push_back(layer);
													})
													.entity();
			if (prevA != ecs::EntityBad) {
				wld.add(prevA, ecs::Pair(ecs::DependsOn, sA));
				wld.add(prevA, ecs::Pair(ecs::DependsOn, sB));
				wld.add(prevB, ecs::Pair(ecs::DependsOn, sA));
				wld.add(prevB, ecs::Pair(ecs::DependsOn, sB));
			}
			prevA = sA;
			prevB = sB;
		}

		wld.systems_run();
		CHECK(visitedLayers.size() == Layers * 2U);
		for (uint32_t idx = 1; idx < visitedLayers.size(); ++idx)
			CHECK(visitedLayers[idx - 1] <= visitedLayers[idx]);
	}

	// 2. Cycle mixed with acyclic branch stays deterministic and does not poison acyclic depths.
	{
		TestWorld twld;
		const auto e = wld.add();
		wld.add<Position>(e, {1.0f, 0.0f, 0.0f});

		cnt::darr<uint32_t> order;
		const auto cycA = wld.system().all<Position>().on_each([&](const Position&) {
			order.push_back(1);
		}).entity();
		const auto cycB = wld.system().all<Position>().on_each([&](const Position&) {
			order.push_back(2);
		}).entity();
		const auto acycChild = wld.system().all<Position>().on_each([&](const Position&) {
			order.push_back(3);
		}).entity();
		const auto acycRoot = wld.system().all<Position>().on_each([&](const Position&) {
			order.push_back(4);
		}).entity();

		wld.add(cycA, ecs::Pair(ecs::DependsOn, cycB));
		wld.add(cycB, ecs::Pair(ecs::DependsOn, cycA));
		wld.add(acycChild, ecs::Pair(ecs::DependsOn, acycRoot));

		wld.systems_run();
		CHECK(order.size() == 4U);
		const auto posChild = core::get_index(order, 3U);
		const auto posRoot = core::get_index(order, 4U);
		CHECK(posChild < posRoot);
	}

	// 3. Parallel systems with an explicit DependsOn edge flush deferred commands before the dependent runs.
	{
		struct BatchProdTag {};
		struct BatchConsTag {};

		TestWorld twld;
		(void)wld.add<BatchProdTag>();
		(void)wld.add<BatchConsTag>();
		const auto e = wld.add();
		wld.add<BatchProdTag>(e);
		wld.add<Position>(e, {1.0f, 0.0f, 0.0f});

		std::atomic<uint32_t> consHits{0};
		std::atomic<uint32_t> indepHits{0};

		const auto prod = wld.system()
													.mode(ecs::QueryExecType::Parallel)
													.all<BatchProdTag>()
													.on_each([&](ecs::Iter& it) {
														auto& cb = it.cmd_buffer_mt();
														const auto ents = it.view<ecs::Entity>();
														GAIA_EACH(it) {
															cb.add<BatchConsTag>(ents[i]);
														}
													})
													.entity();
		const auto cons = wld.system()
													.mode(ecs::QueryExecType::Parallel)
													.all<BatchConsTag>()
													.on_each([&](ecs::Iter& it) {
														consHits.fetch_add(it.size(), std::memory_order_relaxed);
													})
													.entity();
		// Independent parallel system at depth 0 alongside cons/prod.
		(void)wld.system()
				.mode(ecs::QueryExecType::Parallel)
				.all<Position>()
				.on_each([&](const Position&) {
					indepHits.fetch_add(1U, std::memory_order_relaxed);
				});

		wld.add(prod, ecs::Pair(ecs::DependsOn, cons));
		wld.systems_run();

		CHECK(consHits.load() == 1U);
		CHECK(indepHits.load() == 1U);
	}
}
