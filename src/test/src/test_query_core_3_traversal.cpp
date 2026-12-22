#include "test_common.h"

TEST_CASE("Relationship") {
	SUBCASE("Simple") {
		TestWorld twld;
		auto wolf = wld.add();
		auto rabbit = wld.add();
		auto carrot = wld.add();
		auto eats = wld.add();

		wld.add(rabbit, {eats, carrot});
		wld.add(wolf, {eats, rabbit});

		CHECK(wld.has(rabbit, {eats, carrot}));
		CHECK(wld.has(wolf, {eats, rabbit}));
		CHECK_FALSE(wld.has(wolf, {eats, carrot}));
		CHECK_FALSE(wld.has(rabbit, {eats, wolf}));

		{
			auto q = wld.query().add({ecs::QueryOpKind::All, ecs::QueryAccess::None, ecs::Pair(eats, carrot)});
			// auto q = wld.query().all<ecs::Pair(eats, carrot)>();
			const auto cnt = q.count();
			CHECK(cnt == 1);

			uint32_t i = 0;
			q.each([&](ecs::Entity entity) {
				CHECK(entity == rabbit);
				++i;
			});
			CHECK(i == cnt);
		}
		{
			auto q = wld.query().add("(%e, %e)", eats.value(), carrot.value());
			const auto cnt = q.count();
			CHECK(cnt == 1);

			uint32_t i = 0;
			q.each([&](ecs::Entity entity) {
				CHECK(entity == rabbit);
				++i;
			});
			CHECK(i == cnt);
		}

		{
			auto q = wld.query().add({ecs::QueryOpKind::All, ecs::QueryAccess::None, ecs::Pair(eats, rabbit)});
			// auto q = wld.query().all<ecs::Pair(eats, rabbit)>();
			const auto cnt = q.count();
			CHECK(cnt == 1);

			uint32_t i = 0;
			q.each([&](ecs::Entity entity) {
				CHECK(entity == wolf);
				++i;
			});
			CHECK(i == cnt);
		}
	}

	SUBCASE("Simple - bulk") {
		TestWorld twld;
		auto wolf = wld.add();
		auto rabbit = wld.add();
		auto carrot = wld.add();
		auto eats = wld.add();

		wld.build(rabbit).add({eats, carrot});
		wld.build(wolf).add({eats, rabbit});

		CHECK(wld.has(rabbit, {eats, carrot}));
		CHECK(wld.has(wolf, {eats, rabbit}));
		CHECK_FALSE(wld.has(wolf, {eats, carrot}));
		CHECK_FALSE(wld.has(rabbit, {eats, wolf}));

		{
			auto q = wld.query().add({ecs::QueryOpKind::All, ecs::QueryAccess::None, ecs::Pair(eats, carrot)});
			// auto q = wld.query().all<ecs::Pair(eats, carrot)>();
			const auto cnt = q.count();
			CHECK(cnt == 1);

			uint32_t i = 0;
			q.each([&](ecs::Entity entity) {
				CHECK(entity == rabbit);
				++i;
			});
			CHECK(i == cnt);
		}

		{
			auto q = wld.query().add({ecs::QueryOpKind::All, ecs::QueryAccess::None, ecs::Pair(eats, rabbit)});
			// auto q = wld.query().all<ecs::Pair(eats, rabbit)>();
			const auto cnt = q.count();
			CHECK(cnt == 1);

			uint32_t i = 0;
			q.each([&](ecs::Entity entity) {
				CHECK(entity == wolf);
				++i;
			});
			CHECK(i == cnt);
		}
	}

	SUBCASE("Intermediate") {
		TestWorld twld;
		auto wolf = wld.add();
		auto hare = wld.add();
		auto rabbit = wld.add();
		auto carrot = wld.add();
		auto eats = wld.add();

		wld.add(rabbit, {eats, carrot});
		wld.add(hare, {eats, carrot});
		wld.add(wolf, {eats, rabbit});

		{
			auto q = wld.query().add({ecs::QueryOpKind::All, ecs::QueryAccess::None, ecs::Pair(eats, carrot)});
			const auto cnt = q.count();
			CHECK(cnt == 2);

			uint32_t i = 0;
			q.each([&](ecs::Entity entity) {
				const bool isRabbit = entity == rabbit;
				const bool isHare = entity == hare;
				const bool is = isRabbit || isHare;
				CHECK(is);
				++i;
			});
			CHECK(i == cnt);
		}

		{
			auto q = wld.query().add({ecs::QueryOpKind::All, ecs::QueryAccess::None, ecs::Pair(eats, rabbit)});
			const auto cnt = q.count();
			CHECK(cnt == 1);

			uint32_t i = 0;
			q.each([&](ecs::Entity entity) {
				CHECK(entity == wolf);
				++i;
			});
			CHECK(i == cnt);
		}

		{
			auto q = wld.query().add({ecs::QueryOpKind::All, ecs::QueryAccess::None, ecs::Pair(eats, ecs::All)});
			const auto cnt = q.count();
			CHECK(cnt == 3);

			uint32_t i = 0;
			q.each([&](ecs::Entity entity) {
				const bool isRabbit = entity == rabbit;
				const bool isHare = entity == hare;
				const bool isWolf = entity == wolf;
				const bool is = isRabbit || isHare || isWolf;
				CHECK(is);
				++i;
			});
			CHECK(i == cnt);
		}

		{
			auto q = wld.query().add({ecs::QueryOpKind::All, ecs::QueryAccess::None, ecs::Pair(ecs::All, carrot)});
			const auto cnt = q.count();
			CHECK(cnt == 2);

			uint32_t i = 0;
			q.each([&](ecs::Entity entity) {
				const bool isRabbit = entity == rabbit;
				const bool isHare = entity == hare;
				const bool is = isRabbit || isHare;
				CHECK(is);
				++i;
			});
			CHECK(i == cnt);
		}

		{
			auto q = wld.query()
									 .add({ecs::QueryOpKind::All, ecs::QueryAccess::None, ecs::Pair(ecs::All, ecs::All)})
									 .no<ecs::Core_>()
									 .no<ecs::System_>();
			const auto cnt = q.count();
			CHECK(cnt == 3);

			uint32_t i = 0;
			q.each([&](ecs::Entity entity) {
				if (entity <= ecs::GAIA_ID(LastCoreComponent))
					return;
				const bool isRabbit = entity == rabbit;
				const bool isHare = entity == hare;
				const bool isWolf = entity == wolf;
				const bool is = isRabbit || isHare || isWolf;
				CHECK(is);
				++i;
			});
			CHECK(i == 3);
		}
	}

	SUBCASE("Exclusive") {
		TestWorld twld;

		auto on = wld.add();
		auto off = wld.add();

		auto toggled = wld.add();
		wld.add(toggled, ecs::Exclusive);

		auto wallSwitch = wld.add();
		wld.add(wallSwitch, {toggled, on});
		CHECK(wld.has(wallSwitch, {toggled, on}));
		CHECK_FALSE(wld.has(wallSwitch, {toggled, off}));
		wld.add(wallSwitch, {toggled, off});
		CHECK_FALSE(wld.has(wallSwitch, {toggled, on}));
		CHECK(wld.has(wallSwitch, {toggled, off}));

		{
			auto q = wld.query().all(ecs::Pair(toggled, on));
			const auto cnt = q.count();
			CHECK(cnt == 0);

			uint32_t i = 0;
			q.each([&]([[maybe_unused]] ecs::Iter& it) {
				++i;
			});
			CHECK(i == 0);
		}
		{
			auto q = wld.query().all(ecs::Pair(toggled, off));
			const auto cnt = q.count();
			CHECK(cnt == 1);

			uint32_t i = 0;
			q.each([&]([[maybe_unused]] ecs::Iter& it) {
				++i;
			});
			CHECK(i == 1);
		}
		{
			auto q = wld.query().all(ecs::Pair(toggled, ecs::All));
			const auto cnt = q.count();
			CHECK(cnt == 1);

			uint32_t i = 0;
			q.each([&](ecs::Iter& it) {
				const bool hasOn = it.has({toggled, on});
				const bool hasOff = it.has({toggled, off});
				CHECK_FALSE(hasOn);
				CHECK(hasOff);
				++i;
			});
			CHECK(i == 1);
		}
	}
}

TEST_CASE("Relationship target/relation") {
	TestWorld twld;

	auto wolf = wld.add();
	auto hates = wld.add();
	auto rabbit = wld.add();
	auto carrot = wld.add();
	auto salad = wld.add();
	auto eats = wld.add();

	wld.add(rabbit, {eats, carrot});
	wld.add(rabbit, {eats, salad});
	wld.add(rabbit, {hates, wolf});

	auto e = wld.target(rabbit, eats);
	const bool ret_e = e == carrot || e == salad;
	CHECK(ret_e);

	cnt::sarr_ext<ecs::Entity, 32> out;
	wld.targets(rabbit, eats, [&out](ecs::Entity target) {
		out.push_back(target);
	});
	CHECK(out.size() == 2);
	CHECK(core::has(out, carrot));
	CHECK(core::has(out, salad));
	CHECK(wld.target(rabbit, eats) == carrot);

	out.clear();
	wld.relations(rabbit, salad, [&out](ecs::Entity relation) {
		out.push_back(relation);
	});
	CHECK(out.size() == 1);
	CHECK(core::has(out, eats));
	CHECK(wld.relation(rabbit, salad) == eats);
}

TEST_CASE("Relationship non-adjacent pairs sharing relation or target") {
	TestWorld twld;

	SUBCASE("Interleaved relations and targets") {
		const auto relA = wld.add();
		const auto relB = wld.add();
		const auto relC = wld.add();
		const auto unrelatedRel = wld.add();

		const auto t1 = wld.add();
		const auto t2 = wld.add();
		const auto t3 = wld.add();
		const auto t4 = wld.add();
		const auto t5 = wld.add();
		const auto unrelatedTgt = wld.add();

		CHECK(relA.id() < relB.id());
		CHECK(relB.id() < relC.id());
		CHECK(t1.id() < t2.id());
		CHECK(t2.id() < t3.id());
		CHECK(t3.id() < t4.id());
		CHECK(t4.id() < t5.id());

		const auto entity = wld.add();
		wld.add(entity, {relA, t1});
		wld.add(entity, {relB, t2});
		wld.add(entity, {relA, t3});
		wld.add(entity, {relC, t2});
		wld.add(entity, {relB, t4});
		wld.add(entity, {relA, t5});

		const auto* pArch = ecs::world_entity_archetype(wld, entity);
		CHECK(pArch != nullptr);
		if (pArch == nullptr)
			return;
		CHECK(pArch->pairs() == 6);
		CHECK(pArch->pair_matches(ecs::Pair(relA, ecs::All)) == 3);
		CHECK(pArch->pair_matches(ecs::Pair(relB, ecs::All)) == 2);
		CHECK(pArch->pair_matches(ecs::Pair(relC, ecs::All)) == 1);
		CHECK(pArch->pair_matches(ecs::Pair(ecs::All, t2)) == 2);
		CHECK(pArch->pair_matches(ecs::Pair(relA, t3)) == 1);
		CHECK(pArch->pair_matches(ecs::Pair(relB, t3)) == 0);
		CHECK(pArch->pair_rel_indices(unrelatedRel).empty());
		CHECK(pArch->pair_tgt_indices(unrelatedTgt).empty());

		const auto ids = pArch->ids_view();
		const auto collectRelTargets = [&](ecs::Entity rel) {
			cnt::darr<ecs::Entity> res;
			for (const auto idsIdx: pArch->pair_rel_indices(rel)) {
				const auto pair = ids[idsIdx];
				CHECK(pair.pair());
				CHECK(pair.id() == rel.id());
				res.push_back(wld.get(pair.gen()));
			}
			return res;
		};
		const auto collectTgtRelations = [&](ecs::Entity tgt) {
			cnt::darr<ecs::Entity> res;
			for (const auto idsIdx: pArch->pair_tgt_indices(tgt)) {
				const auto pair = ids[idsIdx];
				CHECK(pair.pair());
				CHECK(pair.gen() == tgt.id());
				res.push_back(wld.get(pair.id()));
			}
			return res;
		};

		{
			const auto relATargets = collectRelTargets(relA);
			CHECK(relATargets.size() == 3);
			if (relATargets.size() == 3) {
				CHECK(relATargets[0] == t1);
				CHECK(relATargets[1] == t3);
				CHECK(relATargets[2] == t5);
			}

			const auto relBTargets = collectRelTargets(relB);
			CHECK(relBTargets.size() == 2);
			if (relBTargets.size() == 2) {
				CHECK(relBTargets[0] == t2);
				CHECK(relBTargets[1] == t4);
			}

			const auto relCTargets = collectRelTargets(relC);
			CHECK(relCTargets.size() == 1);
			if (relCTargets.size() == 1)
				CHECK(relCTargets[0] == t2);

			const auto t2Relations = collectTgtRelations(t2);
			CHECK(t2Relations.size() == 2);
			if (t2Relations.size() == 2) {
				CHECK(t2Relations[0] == relB);
				CHECK(t2Relations[1] == relC);
			}
		}

		{
			cnt::darr<ecs::Entity> targets;
			wld.targets(entity, relA, [&](ecs::Entity target) {
				targets.push_back(target);
			});
			CHECK(targets.size() == 3);
			if (targets.size() == 3) {
				CHECK(targets[0] == t1);
				CHECK(targets[1] == t3);
				CHECK(targets[2] == t5);
			}
			CHECK(wld.target(entity, relA) == t1);

			targets.clear();
			wld.targets_if(entity, relA, [&](ecs::Entity target) {
				targets.push_back(target);
				return targets.size() < 2;
			});
			CHECK(targets.size() == 2);
			if (targets.size() == 2) {
				CHECK(targets[0] == t1);
				CHECK(targets[1] == t3);
			}

			cnt::darr<ecs::Entity> rels;
			wld.relations(entity, t2, [&](ecs::Entity relation) {
				rels.push_back(relation);
			});
			CHECK(rels.size() == 2);
			if (rels.size() == 2) {
				CHECK(rels[0] == relB);
				CHECK(rels[1] == relC);
			}
			CHECK(wld.relation(entity, t2) == relB);

			rels.clear();
			wld.relations_if(entity, t2, [&](ecs::Entity relation) {
				rels.push_back(relation);
				return false;
			});
			CHECK(rels.size() == 1);
			if (rels.size() == 1)
				CHECK(rels[0] == relB);
		}

		{
			auto qRelA = wld.query().all(ecs::Pair(relA, ecs::All));
			auto uqRelA = wld.uquery().all(ecs::Pair(relA, ecs::All));
			auto qT2 = wld.query().all(ecs::Pair(ecs::All, t2));
			auto qExact = wld.query().all(ecs::Pair(relA, t5));
			CHECK(qRelA.count() == 1);
			CHECK(uqRelA.count() == 1);
			CHECK(qT2.count() == 1);
			CHECK(qExact.count() == 1);
		}

		wld.del(entity, ecs::Pair(relA, t1));
		{
			cnt::darr<ecs::Entity> targets;
			wld.targets(entity, relA, [&](ecs::Entity target) {
				targets.push_back(target);
			});
			CHECK(targets.size() == 2);
			if (targets.size() == 2) {
				CHECK(targets[0] == t3);
				CHECK(targets[1] == t5);
			}
			CHECK(wld.target(entity, relA) == t3);
		}
	}

	SUBCASE("Non-adjacent Is pairs") {
		const auto otherRel = wld.add();
		const auto base1 = wld.add();
		const auto midTarget = wld.add();
		const auto base2 = wld.add();
		CHECK(base1.id() < midTarget.id());
		CHECK(midTarget.id() < base2.id());

		const auto entity = wld.add();
		wld.add(entity, ecs::Pair(ecs::Is, base1));
		wld.add(entity, ecs::Pair(otherRel, midTarget));
		wld.add(entity, ecs::Pair(ecs::Is, base2));

		const auto* pArch = ecs::world_entity_archetype(wld, entity);
		CHECK(pArch != nullptr);
		if (pArch == nullptr)
			return;
		CHECK(pArch->pairs() == 3);
		CHECK(pArch->pairs_is() == 2);
		CHECK(pArch->pair_matches(ecs::Pair(ecs::Is, ecs::All)) == 2);

		cnt::darr<ecs::Entity> targets;
		wld.targets(entity, ecs::Is, [&](ecs::Entity target) {
			targets.push_back(target);
		});
		CHECK(targets.size() == 2);
		if (targets.size() == 2) {
			CHECK(targets[0] == base1);
			CHECK(targets[1] == base2);
		}
		CHECK(wld.is(entity, base1));
		CHECK(wld.is(entity, base2));
		CHECK_FALSE(wld.is(entity, midTarget));

		auto qBase2Semantic = wld.query().all(ecs::Pair(ecs::Is, base2));
		CHECK(qBase2Semantic.count() == 2);
		auto qBase2Direct = wld.query().is(base2, ecs::QueryTermOptions{}.direct());
		CHECK(qBase2Direct.count() == 1);
	}

	SUBCASE("Max components interleaved pairs") {
		const auto rel0 = wld.add();
		const auto rel1 = wld.add();

		cnt::sarr<ecs::Entity, ecs::ChunkHeader::MAX_COMPONENTS> targets;
		GAIA_FOR(ecs::ChunkHeader::MAX_COMPONENTS) {
			targets[i] = wld.add();
		}

		const auto entity = wld.add();
		GAIA_FOR(ecs::ChunkHeader::MAX_COMPONENTS) {
			wld.add(entity, ecs::Pair((i % 2 == 0) ? rel0 : rel1, targets[i]));
		}

		const auto* pArch = ecs::world_entity_archetype(wld, entity);
		CHECK(pArch != nullptr);
		if (pArch == nullptr)
			return;
		CHECK(pArch->pairs() == ecs::ChunkHeader::MAX_COMPONENTS);
		CHECK(pArch->pair_matches(ecs::Pair(rel0, ecs::All)) == ecs::ChunkHeader::MAX_COMPONENTS / 2);
		CHECK(pArch->pair_matches(ecs::Pair(rel1, ecs::All)) == ecs::ChunkHeader::MAX_COMPONENTS / 2);

		cnt::darr<ecs::Entity> rel0Targets;
		wld.targets(entity, rel0, [&](ecs::Entity target) {
			rel0Targets.push_back(target);
		});
		CHECK(rel0Targets.size() == ecs::ChunkHeader::MAX_COMPONENTS / 2);
		if (rel0Targets.size() == ecs::ChunkHeader::MAX_COMPONENTS / 2) {
			GAIA_EACH(rel0Targets) {
				CHECK(rel0Targets[i] == targets[i * 2]);
			}
		}

		cnt::darr<ecs::Entity> rel1Targets;
		wld.targets(entity, rel1, [&](ecs::Entity target) {
			rel1Targets.push_back(target);
		});
		CHECK(rel1Targets.size() == ecs::ChunkHeader::MAX_COMPONENTS / 2);
		if (rel1Targets.size() == ecs::ChunkHeader::MAX_COMPONENTS / 2) {
			GAIA_EACH(rel1Targets) {
				CHECK(rel1Targets[i] == targets[i * 2 + 1]);
			}
		}

		GAIA_FOR(ecs::ChunkHeader::MAX_COMPONENTS) {
			cnt::darr<ecs::Entity> rels;
			wld.relations(entity, targets[i], [&](ecs::Entity rel) {
				rels.push_back(rel);
			});
			CHECK(rels.size() == 1);
			if (rels.size() == 1)
				CHECK(rels[0] == ((i % 2 == 0) ? rel0 : rel1));
		}
	}
}

TEST_CASE("Relationship source traversal") {
	TestWorld twld;

	auto rel = wld.add();

	auto root = wld.add();
	auto a = wld.add();
	auto b = wld.add();
	auto c = wld.add();
	auto d = wld.add();
	auto e = wld.add();

	wld.add(a, {rel, root});
	wld.add(b, {rel, root});
	wld.add(c, {rel, a});
	wld.add(d, {rel, b});
	wld.add(e, {rel, b});
	wld.add(e, {rel, c});

	{
		cnt::darr<ecs::Entity> direct;
		wld.sources(rel, root, [&direct](ecs::Entity source) {
			direct.push_back(source);
		});

		CHECK(direct.size() == 2);
		CHECK(core::has(direct, a));
		CHECK(core::has(direct, b));
	}

	{
		cnt::darr<ecs::Entity> bfs;
		wld.sources_bfs(rel, root, [&bfs](ecs::Entity source) {
			bfs.push_back(source);
		});

		CHECK(bfs.size() == 5);
		CHECK(bfs[0] == a);
		CHECK(bfs[1] == b);
		CHECK(bfs[2] == c);
		CHECK(bfs[3] == d);
		CHECK(bfs[4] == e);
	}

	{
		uint32_t visited = 0;
		const bool stopped = wld.sources_bfs_if(rel, root, [&](ecs::Entity source) {
			++visited;
			return source == d;
		});

		CHECK(stopped);
		CHECK(visited == 4);
	}

	{
		auto f = wld.add();
		wld.add(f, {rel, c});

		cnt::darr<ecs::Entity> bfs;
		wld.sources_bfs(rel, root, [&bfs](ecs::Entity source) {
			bfs.push_back(source);
		});

		CHECK(bfs.size() == 6);
		CHECK(bfs[0] == a);
		CHECK(bfs[1] == b);
		CHECK(bfs[2] == c);
		CHECK(bfs[3] == d);
		CHECK(bfs[4] == e);
		CHECK(bfs[5] == f);
	}
}

TEST_CASE("Relationship traversal APIs ignore stale recycled targets") {
	TestWorld twld;

	const auto rel = wld.add();
	const auto root = wld.add();
	const auto child = wld.add();
	wld.add(child, {rel, root});

	wld.del(root);
	wld.update();

	ecs::Entity recycled = ecs::EntityBad;
	for (uint32_t i = 0; i < 64 && recycled == ecs::EntityBad; ++i) {
		const auto candidate = wld.add();
		if (candidate.id() == root.id())
			recycled = candidate;
	}
	if (recycled != ecs::EntityBad)
		CHECK(recycled.gen() != root.gen());

	cnt::darr<ecs::Entity> direct;
	wld.sources(rel, root, [&](ecs::Entity source) {
		direct.push_back(source);
	});
	CHECK(direct.empty());

	uint32_t directIfHits = 0;
	wld.sources_if(rel, root, [&](ecs::Entity) {
		++directIfHits;
		return false;
	});
	CHECK(directIfHits == 0);

	cnt::darr<ecs::Entity> bfs;
	wld.sources_bfs(rel, root, [&](ecs::Entity source) {
		bfs.push_back(source);
	});
	CHECK(bfs.empty());

	uint32_t bfsIfHits = 0;
	const bool stopped = wld.sources_bfs_if(rel, root, [&](ecs::Entity) {
		++bfsIfHits;
		return true;
	});
	CHECK_FALSE(stopped);
	CHECK(bfsIfHits == 0);
}

TEST_CASE("Relationship traversal APIs ignore stale recycled relations") {
	TestWorld twld;

	const auto rel = wld.add();
	const auto root = wld.add();
	const auto child = wld.add();
	wld.add(child, {rel, root});

	wld.del(rel);
	wld.update();

	ecs::Entity recycled = ecs::EntityBad;
	for (uint32_t i = 0; i < 64 && recycled == ecs::EntityBad; ++i) {
		const auto candidate = wld.add();
		if (candidate.id() == rel.id())
			recycled = candidate;
	}
	if (recycled != ecs::EntityBad)
		CHECK(recycled.gen() != rel.gen());

	CHECK(wld.target(child, rel) == ecs::EntityBad);

	cnt::darr<ecs::Entity> targets;
	wld.targets(child, rel, [&](ecs::Entity target) {
		targets.push_back(target);
	});
	CHECK(targets.empty());

	cnt::darr<ecs::Entity> direct;
	wld.sources(rel, root, [&](ecs::Entity source) {
		direct.push_back(source);
	});
	CHECK(direct.empty());

	cnt::darr<ecs::Entity> trav;
	wld.targets_trav(rel, child, [&](ecs::Entity target) {
		trav.push_back(target);
	});
	CHECK(trav.empty());

	uint32_t travIfHits = 0;
	const bool stopped = wld.targets_trav_if(rel, child, [&](ecs::Entity) {
		++travIfHits;
		return false;
	});
	CHECK_FALSE(stopped);
	CHECK(travIfHits == 0);
}

TEST_CASE("Relationship wildcard source traversal") {
	TestWorld twld;

	auto rel0 = wld.add();
	auto rel1 = wld.add();

	auto root = wld.add();
	auto a = wld.add();
	auto b = wld.add();
	auto c = wld.add();
	auto d = wld.add();

	wld.add(a, {rel0, root});
	wld.add(b, {rel1, root});
	wld.add(c, {rel0, root});
	wld.parent(d, root);

	cnt::darr<ecs::Entity> direct;
	wld.sources(ecs::All, root, [&direct](ecs::Entity source) {
		direct.push_back(source);
	});

	CHECK(direct.size() == 4);
	CHECK(core::has(direct, a));
	CHECK(core::has(direct, b));
	CHECK(core::has(direct, c));
	CHECK(core::has(direct, d));

	uint32_t visited = 0;
	wld.sources_if(ecs::All, root, [&](ecs::Entity) {
		++visited;
		return false;
	});
	CHECK(visited == 1);
}

TEST_CASE("Relationship wildcard source traversal after change") {
	TestWorld twld;

	auto rel0 = wld.add();
	auto rel1 = wld.add();

	auto target = wld.add();
	auto a = wld.add();
	auto b = wld.add();
	auto c = wld.add();

	wld.add(a, {rel0, target});
	wld.add(b, {rel1, target});

	cnt::darr<ecs::Entity> sources;
	wld.sources(ecs::All, target, [&sources](ecs::Entity source) {
		sources.push_back(source);
	});

	CHECK(sources.size() == 2);
	CHECK(core::has(sources, a));
	CHECK(core::has(sources, b));

	wld.add(c, {rel1, target});

	sources.clear();
	wld.sources(ecs::All, target, [&sources](ecs::Entity source) {
		sources.push_back(source);
	});

	CHECK(sources.size() == 3);
	CHECK(core::has(sources, a));
	CHECK(core::has(sources, b));
	CHECK(core::has(sources, c));
}

TEST_CASE("Relationship wildcard source traversal while new sources keep appearing") {
	TestWorld twld;

	auto rel0 = wld.add();
	auto rel1 = wld.add();
	auto target = wld.add();

	constexpr uint32_t SourceCnt = 300;
	cnt::darr<ecs::Entity> sources;
	GAIA_FOR(SourceCnt) {
		// Each new source has an id the visit stamp table has not covered yet
		auto source = wld.add();
		wld.add(source, {rel0, target});
		// A source linked through two relations must still be reported once
		if (i % 3 == 0)
			wld.add(source, {rel1, target});

		sources.clear();
		wld.sources(ecs::All, target, [&sources](ecs::Entity entity) {
			sources.push_back(entity);
		});
		CHECK(sources.size() == i + 1);
		CHECK(core::has(sources, source));
	}
}

TEST_CASE("Query - new archetypes reach many cached queries") {
	TestWorld twld;

	// Distinct query shapes get distinct handles. The no() queries all select Position, so every new
	// archetype with Position is routed to each of them in a single pass.
	constexpr uint32_t QueryCnt = 300;
	cnt::darr<ecs::Entity> tags;
	cnt::darr<ecs::Query> queriesAll;
	cnt::darr<ecs::Query> queriesNo;
	GAIA_FOR(QueryCnt) {
		tags.push_back(wld.add());
		queriesAll.push_back(wld.query().all<Position>().all(tags[i]));
		queriesNo.push_back(wld.query().all<Position>().no(tags[i]));
	}

	// Build each query cache before the archetypes it has to pick up exist
	GAIA_FOR(QueryCnt) {
		CHECK(queriesAll[i].count() == 0);
		CHECK(queriesNo[i].count() == 0);
	}

	uint32_t entityCnt = 0;
	for (uint32_t i = 0; i < QueryCnt; i += 7) {
		auto e = wld.add();
		wld.add<Position>(e);
		wld.add(e, tags[i]);
		++entityCnt;
	}

	GAIA_FOR(QueryCnt) {
		const uint32_t withTag = i % 7 == 0 ? 1U : 0U;
		CHECK(queriesAll[i].count() == withTag);
		CHECK(queriesNo[i].count() == entityCnt - withTag);
	}
}

TEST_CASE("Query - entity collection appends across many chunks") {
	TestWorld twld;

	// Enough entities to fill several chunks, every tenth one disabled
	constexpr uint32_t EntityCnt = 10000;
	cnt::darr<ecs::Entity> entities;
	GAIA_FOR(EntityCnt) {
		auto e = wld.add();
		wld.add<Position>(e, {(float)i, 0, 0});
		entities.push_back(e);
	}
	for (uint32_t i = 0; i < EntityCnt; i += 10)
		wld.enable(entities[i], false);

	auto q = wld.query().all<Position>();
	uint32_t chunkCnt = 0;
	q.each([&chunkCnt](ecs::Iter&) {
		++chunkCnt;
	});
	CHECK(chunkCnt > 2);

	const auto sentinel = wld.add();

	SUBCASE("enabled query matches") {
		cnt::darr<ecs::Entity> out;
		out.push_back(sentinel);
		q.collect_entities_enabled(out);

		CHECK(out.size() == 1 + EntityCnt - EntityCnt / 10);
		CHECK(out[0] == sentinel);
		cnt::darr<ecs::Entity> sorted;
		for (uint32_t i = 1; i < out.size(); ++i)
			sorted.push_back(out[i]);
		core::sort(sorted, core::is_smaller<ecs::Entity>{});
		uint32_t idx = 0;
		GAIA_FOR(EntityCnt) {
			if (i % 10 == 0)
				continue;
			CHECK(sorted[idx] == entities[i]);
			++idx;
		}
	}

	SUBCASE("direct term entities") {
		cnt::darr<ecs::Entity> out;
		out.push_back(sentinel);
		wld.collect_direct_term_entities(wld.add<Position>().entity, out);

		CHECK(out.size() == 1 + EntityCnt);
		CHECK(out[0] == sentinel);
		cnt::darr<ecs::Entity> sorted;
		for (uint32_t i = 1; i < out.size(); ++i)
			sorted.push_back(out[i]);
		core::sort(sorted, core::is_smaller<ecs::Entity>{});
		GAIA_FOR(EntityCnt) CHECK(sorted[i] == entities[i]);
	}
}

TEST_CASE("Relationship wildcard target traversal") {
	TestWorld twld;

	auto rel0 = wld.add();
	auto rel1 = wld.add();

	auto root = wld.add();
	auto a = wld.add();
	auto b = wld.add();
	auto c = wld.add();

	wld.add(a, {rel0, root});
	wld.add(a, {rel1, b});
	wld.add(a, {rel0, c});
	wld.parent(a, root);

	cnt::darr<ecs::Entity> direct;
	wld.targets(a, ecs::All, [&direct](ecs::Entity target) {
		direct.push_back(target);
	});

	CHECK(direct.size() == 3);
	CHECK(core::has(direct, root));
	CHECK(core::has(direct, b));
	CHECK(core::has(direct, c));

	const auto first = wld.target(a, ecs::All);
	CHECK((first == root || first == b || first == c));

	uint32_t visited = 0;
	wld.targets_if(a, ecs::All, [&](ecs::Entity) {
		++visited;
		return false;
	});
	CHECK(visited == 1);
}

TEST_CASE("Relationship wildcard target traversal after change") {
	TestWorld twld;

	auto rel0 = wld.add();
	auto rel1 = wld.add();

	auto source = wld.add();
	auto a = wld.add();
	auto b = wld.add();
	auto c = wld.add();

	wld.add(source, {rel0, a});
	wld.add(source, {rel1, b});

	cnt::darr<ecs::Entity> targets;
	wld.targets(source, ecs::All, [&targets](ecs::Entity target) {
		targets.push_back(target);
	});

	CHECK(targets.size() == 2);
	CHECK(core::has(targets, a));
	CHECK(core::has(targets, b));

	wld.add(source, {rel1, c});

	targets.clear();
	wld.targets(source, ecs::All, [&targets](ecs::Entity target) {
		targets.push_back(target);
	});

	CHECK(targets.size() == 3);
	CHECK(core::has(targets, a));
	CHECK(core::has(targets, b));
	CHECK(core::has(targets, c));
}

TEST_CASE("Relationship wildcard target traversal with many exclusive dontfragment relations") {
	TestWorld twld;

	constexpr uint32_t N = 128;
	auto source = wld.add();

	cnt::darr<ecs::Entity> expected;
	expected.reserve(N);

	GAIA_FOR(N) {
		auto rel = wld.add();
		wld.add(rel, ecs::Exclusive);
		wld.add(rel, ecs::DontFragment);

		auto target = wld.add();
		expected.push_back(target);
		wld.add(source, {rel, target});
	}

	cnt::darr<ecs::Entity> targets;
	wld.targets(source, ecs::All, [&targets](ecs::Entity target) {
		targets.push_back(target);
	});

	CHECK(targets.size() == N);
	for (auto target: expected)
		CHECK(core::has(targets, target));
	CHECK(wld.target(source, ecs::All) != ecs::EntityBad);
}

TEST_CASE("Exclusive dontfragment relation rebinding updates wildcard membership and traversal") {
	TestWorld twld;

	const auto rel = wld.add();
	wld.add(rel, ecs::Exclusive);
	wld.add(rel, ecs::DontFragment);

	const auto targetA = wld.add();
	const auto targetB = wld.add();
	const auto sourceA = wld.add();
	const auto sourceB = wld.add();

	wld.add(sourceA, {rel, targetA});
	wld.add(sourceB, {rel, targetA});

	CHECK(wld.has(sourceA, ecs::Pair(rel, targetA)));
	CHECK(wld.has(sourceA, ecs::Pair(ecs::All, targetA)));
	CHECK(wld.has(sourceA, ecs::Pair(ecs::All, ecs::All)));

	wld.add(sourceA, {rel, targetA});

	cnt::darr<ecs::Entity> sourcesA;
	wld.sources(rel, targetA, [&sourcesA](ecs::Entity source) {
		sourcesA.push_back(source);
	});
	CHECK(sourcesA.size() == 2);
	CHECK(core::has(sourcesA, sourceA));
	CHECK(core::has(sourcesA, sourceB));

	wld.add(sourceA, {rel, targetB});

	CHECK_FALSE(wld.has(sourceA, ecs::Pair(rel, targetA)));
	CHECK(wld.has(sourceA, ecs::Pair(rel, targetB)));
	CHECK_FALSE(wld.has(sourceA, ecs::Pair(ecs::All, targetA)));
	CHECK(wld.has(sourceA, ecs::Pair(ecs::All, targetB)));
	CHECK(wld.has(sourceA, ecs::Pair(ecs::All, ecs::All)));
	CHECK(wld.target(sourceA, rel) == targetB);

	sourcesA.clear();
	wld.sources(rel, targetA, [&sourcesA](ecs::Entity source) {
		sourcesA.push_back(source);
	});
	CHECK(sourcesA.size() == 1);
	CHECK(sourcesA[0] == sourceB);

	cnt::darr<ecs::Entity> sourcesB;
	wld.sources(rel, targetB, [&sourcesB](ecs::Entity source) {
		sourcesB.push_back(source);
	});
	CHECK(sourcesB.size() == 1);
	CHECK(sourcesB[0] == sourceA);

	uint32_t visited = 0;
	wld.sources_if(rel, targetB, [&](ecs::Entity source) {
		++visited;
		CHECK(source == sourceA);
		return false;
	});
	CHECK(visited == 1);
}

TEST_CASE("Pair wildcard relation maps preserve shared entries after relation deletion") {
	TestWorld twld;

	const auto relA = wld.add();
	const auto relB = wld.add();
	const auto targetA = wld.add();
	const auto targetB = wld.add();
	const auto sourceA = wld.add();
	const auto sourceB = wld.add();
	const auto sourceC = wld.add();

	wld.add(sourceA, ecs::Pair(relA, targetA));
	wld.add(sourceB, ecs::Pair(relA, targetB));
	wld.add(sourceC, ecs::Pair(relB, targetA));

	auto contains = [](const cnt::set<ecs::EntityLookupKey>* set, ecs::Entity entity) {
		return set != nullptr && set->find(ecs::EntityLookupKey(entity)) != set->end();
	};

	CHECK(contains(wld.targets(relA), targetA));
	CHECK(contains(wld.targets(relA), targetB));
	CHECK(contains(wld.targets(ecs::All), targetA));
	CHECK(contains(wld.targets(ecs::All), targetB));
	CHECK(contains(wld.relations(targetA), relA));
	CHECK(contains(wld.relations(targetA), relB));
	CHECK(contains(wld.relations(ecs::All), relA));
	CHECK(contains(wld.relations(ecs::All), relB));

	wld.del(relA);
	wld.update();

	CHECK(contains(wld.targets(ecs::All), targetA));
	CHECK(contains(wld.relations(targetA), relB));
	CHECK(contains(wld.relations(ecs::All), relB));
}

TEST_CASE("Pair wildcard relation maps remove deleted target entries only") {
	TestWorld twld;

	const auto relA = wld.add();
	const auto relB = wld.add();
	const auto targetA = wld.add();
	const auto targetB = wld.add();
	const auto sourceA = wld.add();
	const auto sourceB = wld.add();
	const auto sourceC = wld.add();

	wld.add(sourceA, ecs::Pair(relA, targetA));
	wld.add(sourceB, ecs::Pair(relB, targetA));
	wld.add(sourceC, ecs::Pair(relA, targetB));

	auto contains = [](const cnt::set<ecs::EntityLookupKey>* set, ecs::Entity entity) {
		return set != nullptr && set->find(ecs::EntityLookupKey(entity)) != set->end();
	};

	CHECK(contains(wld.targets(relA), targetA));
	CHECK(contains(wld.targets(relA), targetB));
	CHECK(contains(wld.targets(relB), targetA));
	CHECK(contains(wld.targets(ecs::All), targetA));
	CHECK(contains(wld.targets(ecs::All), targetB));
	CHECK(contains(wld.relations(targetA), relA));
	CHECK(contains(wld.relations(targetA), relB));
	CHECK(contains(wld.relations(targetB), relA));
	CHECK(contains(wld.relations(ecs::All), relA));
	CHECK(contains(wld.relations(ecs::All), relB));

	wld.del(targetA);
	wld.update();

	CHECK_FALSE(contains(wld.targets(relA), targetA));
	CHECK(contains(wld.targets(relA), targetB));
	CHECK_FALSE(contains(wld.targets(relB), targetA));
	CHECK_FALSE(contains(wld.targets(ecs::All), targetA));
	CHECK(contains(wld.targets(ecs::All), targetB));
	CHECK(contains(wld.relations(targetB), relA));
	CHECK(contains(wld.relations(ecs::All), relA));
	CHECK_FALSE(contains(wld.relations(ecs::All), relB));
}

TEST_CASE("Deleting exclusive dontfragment relation entity clears non-fragmenting bindings") {
	TestWorld twld;

	const auto rel = wld.add();
	wld.add(rel, ecs::Exclusive);
	wld.add(rel, ecs::DontFragment);

	const auto targetA = wld.add();
	const auto targetB = wld.add();
	const auto sourceA = wld.add();
	const auto sourceB = wld.add();

	wld.add(sourceA, {rel, targetA});
	wld.add(sourceB, {rel, targetB});

	CHECK(wld.has(sourceA, ecs::Pair(rel, targetA)));
	CHECK(wld.has(sourceB, ecs::Pair(rel, targetB)));
	CHECK(wld.has(sourceA, ecs::Pair(ecs::All, ecs::All)));
	CHECK(wld.has(sourceB, ecs::Pair(ecs::All, ecs::All)));

	wld.del(rel);
	wld.update();

	CHECK_FALSE(wld.has(rel));
	CHECK(wld.has(sourceA));
	CHECK(wld.has(sourceB));
	CHECK_FALSE(wld.has(sourceA, ecs::Pair(rel, targetA)));
	CHECK_FALSE(wld.has(sourceB, ecs::Pair(rel, targetB)));
	CHECK_FALSE(wld.has(sourceA, ecs::Pair(ecs::All, ecs::All)));
	CHECK_FALSE(wld.has(sourceB, ecs::Pair(ecs::All, ecs::All)));
	CHECK(wld.target(sourceA, ecs::All) == ecs::EntityBad);
	CHECK(wld.target(sourceB, ecs::All) == ecs::EntityBad);

	cnt::darr<ecs::Entity> targetsA;
	wld.targets(sourceA, ecs::All, [&targetsA](ecs::Entity target) {
		targetsA.push_back(target);
	});
	CHECK(targetsA.empty());

	cnt::darr<ecs::Entity> targetsB;
	wld.targets(sourceB, ecs::All, [&targetsB](ecs::Entity target) {
		targetsB.push_back(target);
	});
	CHECK(targetsB.empty());
}

TEST_CASE("ChildOf source hierarchy traversal") {
	TestWorld twld;

	auto root = wld.add();
	auto c0 = wld.add();
	auto c1 = wld.add();
	auto c00 = wld.add();
	auto c10 = wld.add();

	wld.child(c0, root);
	wld.child(c1, root);
	wld.child(c00, c0);
	wld.child(c10, c1);

	{
		cnt::darr<ecs::Entity> direct;
		wld.sources(ecs::ChildOf, root, [&direct](ecs::Entity child) {
			direct.push_back(child);
		});

		CHECK(direct.size() == 2);
		CHECK(core::has(direct, c0));
		CHECK(core::has(direct, c1));
	}

	{
		cnt::darr<ecs::Entity> bfs;
		wld.sources_bfs(ecs::ChildOf, root, [&bfs](ecs::Entity child) {
			bfs.push_back(child);
		});

		CHECK(bfs.size() == 4);
		CHECK(bfs[0] == c0);
		CHECK(bfs[1] == c1);
		CHECK(bfs[2] == c00);
		CHECK(bfs[3] == c10);
	}

	{
		wld.enable(c0, false);

		cnt::darr<ecs::Entity> bfs;
		wld.sources_bfs(ecs::ChildOf, root, [&bfs](ecs::Entity child) {
			bfs.push_back(child);
		});

		CHECK(bfs.size() == 2);
		CHECK(bfs[0] == c1);
		CHECK(bfs[1] == c10);
	}
}

TEST_CASE("Query - repeated order_by traversal reuses cache without dropping rows") {
	TestWorld twld;

	struct OrderByCachedPosition {};

	const auto root = wld.add();
	const auto childA = wld.add();
	const auto childB = wld.add();
	wld.add<OrderByCachedPosition>(root);
	wld.add<OrderByCachedPosition>(childA);
	wld.add<OrderByCachedPosition>(childB);
	wld.add(childA, ecs::Pair(ecs::ChildOf, root));
	wld.add(childB, ecs::Pair(ecs::ChildOf, root));

	auto q = wld.query().all<OrderByCachedPosition>();
	auto count_ordered = [&]() {
		uint32_t visited = 0;
		q.order_by(ecs::ChildOf, ecs::TravOrder::Down).each([&](ecs::Entity) {
			++visited;
		});
		return visited;
	};

	CHECK(count_ordered() == 3);
	CHECK(count_ordered() == 3);
}

TEST_CASE("Upward traversal with disabled ancestors") {
	TestWorld twld;

	auto root = wld.add();
	auto parent = wld.add();
	auto child = wld.add();

	wld.child(parent, root);
	wld.child(child, parent);

	{
		cnt::darr<ecs::Entity> up;
		wld.targets_trav(ecs::ChildOf, child, [&up](ecs::Entity entity) {
			up.push_back(entity);
		});

		CHECK(up.size() == 2);
		CHECK(up[0] == parent);
		CHECK(up[1] == root);
	}

	wld.enable(parent, false);

	{
		cnt::darr<ecs::Entity> up;
		wld.targets_trav(ecs::ChildOf, child, [&up](ecs::Entity entity) {
			up.push_back(entity);
		});

		CHECK(up.empty());
	}
}

TEST_CASE("Query entity each traversal order") {
	TestWorld twld;

	auto rel = wld.add();

	auto root = wld.add();
	auto a = wld.add();
	auto b = wld.add();
	auto c = wld.add();

	wld.add<Position>(root, {0, 0, 0});
	wld.add<Position>(a, {0, 0, 0});
	wld.add<Position>(b, {0, 0, 0});
	wld.add<Position>(c, {0, 0, 0});

	// Dependency graph:
	//   root -> a -> c
	//   root -> b
	wld.add(a, {rel, root});
	wld.add(b, {rel, root});
	wld.add(c, {rel, a});

	auto q = wld.query().all<Position>();
	cnt::darray<ecs::Entity> ents;
	q.order_by(rel, ecs::TravOrder::Down).each([&](ecs::Entity e) {
		ents.push_back(e);
	});

	CHECK(ents.size() == 4);
	CHECK(ents[0] == root);
	CHECK(ents[1] == a);
	CHECK(ents[2] == c);
	CHECK(ents[3] == b);

	// Re-run without changes (cache hit expected).
	ents.clear();
	q.order_by(rel, ecs::TravOrder::Down).each([&](ecs::Entity e) {
		ents.push_back(e);
	});
	CHECK(ents.size() == 4);
	CHECK(ents[0] == root);
	CHECK(ents[1] == a);
	CHECK(ents[2] == c);
	CHECK(ents[3] == b);

	// Change dependency topology but keep the same entity set.
	wld.del(b, {rel, root});
	wld.add(b, {rel, c});

	ents.clear();
	q.order_by(rel, ecs::TravOrder::Down).each([&](ecs::Entity e) {
		ents.push_back(e);
	});
	CHECK(ents.size() == 4);
	CHECK(ents[0] == root);
	CHECK(ents[1] == a);
	CHECK(ents[2] == c);
	CHECK(ents[3] == b);
}

TEST_CASE("Query traversal order variants") {
	static_assert(ecs::TravOrder::Preorder == ecs::TravOrder::Down);
	static_assert(ecs::TravOrder::Postorder == ecs::TravOrder::Up);
	static_assert(ecs::TravOrder::ReversePreorder == ecs::TravOrder::ReverseDown);
	static_assert(ecs::TravOrder::ReversePostorder == ecs::TravOrder::ReverseUp);

	TestWorld twld;

	auto rel = wld.add();
	auto root = wld.add();
	auto a = wld.add();
	auto b = wld.add();
	auto c = wld.add();
	auto root2 = wld.add();
	auto d = wld.add();

	wld.add<Position>(root, {0, 0, 0});
	wld.add<Position>(a, {0, 0, 0});
	wld.add<Position>(b, {0, 0, 0});
	wld.add<Position>(c, {0, 0, 0});
	wld.add<Position>(root2, {0, 0, 0});
	wld.add<Position>(d, {0, 0, 0});

	wld.add(a, {rel, root});
	wld.add(b, {rel, root});
	wld.add(c, {rel, a});
	wld.add(d, {rel, root2});

	auto q = wld.query().all<Position>();
	auto collect = [&](ecs::TravOrder order) {
		cnt::darray<ecs::Entity> ents;
		q.order_by(rel, order).each([&](ecs::Entity e) {
			ents.push_back(e);
		});
		return ents;
	};

	{
		auto ents = collect(ecs::TravOrder::Up);
		CHECK(ents.size() == 6);
		CHECK(ents[0] == c);
		CHECK(ents[1] == a);
		CHECK(ents[2] == b);
		CHECK(ents[3] == root);
		CHECK(ents[4] == d);
		CHECK(ents[5] == root2);
	}
	{
		auto ents = collect(ecs::TravOrder::Down);
		CHECK(ents.size() == 6);
		CHECK(ents[0] == root);
		CHECK(ents[1] == a);
		CHECK(ents[2] == c);
		CHECK(ents[3] == b);
		CHECK(ents[4] == root2);
		CHECK(ents[5] == d);
	}
	{
		auto ents = collect(ecs::TravOrder::ReverseUp);
		CHECK(ents.size() == 6);
		CHECK(ents[0] == root2);
		CHECK(ents[1] == d);
		CHECK(ents[2] == root);
		CHECK(ents[3] == b);
		CHECK(ents[4] == a);
		CHECK(ents[5] == c);
	}
	{
		auto ents = collect(ecs::TravOrder::ReverseDown);
		CHECK(ents.size() == 6);
		CHECK(ents[0] == d);
		CHECK(ents[1] == root2);
		CHECK(ents[2] == b);
		CHECK(ents[3] == c);
		CHECK(ents[4] == a);
		CHECK(ents[5] == root);
	}
}

TEST_CASE("Query typed each traversal order") {
	TestWorld twld;

	auto rel = wld.add();

	auto root = wld.add();
	auto a = wld.add();
	auto b = wld.add();
	auto c = wld.add();

	wld.add<Position>(root, {0, 0, 0});
	wld.add<Position>(a, {1, 0, 0});
	wld.add<Position>(b, {2, 0, 0});
	wld.add<Position>(c, {3, 0, 0});

	wld.add(a, {rel, root});
	wld.add(b, {rel, root});
	wld.add(c, {rel, a});

	auto q = wld.query().all<Position>();
	cnt::darray<ecs::Entity> ents;
	cnt::darray<float> xs;
	q.order_by(rel, ecs::TravOrder::Down).each([&](ecs::Entity e, const Position& pos) {
		ents.push_back(e);
		xs.push_back(pos.x);
	});

	CHECK(ents.size() == 4);
	CHECK(xs.size() == 4);
	CHECK(ents[0] == root);
	CHECK(ents[1] == a);
	CHECK(ents[2] == c);
	CHECK(ents[3] == b);
	CHECK(xs[0] == doctest::Approx(0.0f));
	CHECK(xs[1] == doctest::Approx(1.0f));
	CHECK(xs[2] == doctest::Approx(3.0f));
	CHECK(xs[3] == doctest::Approx(2.0f));
}

TEST_CASE("Query iterator each traversal order") {
	TestWorld twld;

	auto rel = wld.add();

	auto root = wld.add();
	auto a = wld.add();
	auto b = wld.add();
	auto c = wld.add();

	wld.add<Position>(root, {0, 0, 0});
	wld.add<Position>(a, {1, 0, 0});
	wld.add<Position>(b, {2, 0, 0});
	wld.add<Position>(c, {3, 0, 0});

	wld.add(a, {rel, root});
	wld.add(b, {rel, root});
	wld.add(c, {rel, a});

	auto q = wld.query().all<Position>();
	cnt::darray<ecs::Entity> ents;
	cnt::darray<float> xs;
	q.order_by(rel, ecs::TravOrder::Down).each([&](ecs::Iter& it) {
		auto entView = it.view<ecs::Entity>();
		auto posView = it.view<Position>();
		GAIA_EACH(it) {
			ents.push_back(entView[i]);
			xs.push_back(posView[i].x);
		}
	});

	CHECK(ents.size() == 4);
	CHECK(xs.size() == 4);
	CHECK(ents[0] == root);
	CHECK(ents[1] == a);
	CHECK(ents[2] == c);
	CHECK(ents[3] == b);
	CHECK(xs[0] == doctest::Approx(0.0f));
	CHECK(xs[1] == doctest::Approx(1.0f));
	CHECK(xs[2] == doctest::Approx(3.0f));
	CHECK(xs[3] == doctest::Approx(2.0f));

	wld.del(b, {rel, root});
	wld.add(b, {rel, c});

	ents.clear();
	xs.clear();
	q.order_by(rel, ecs::TravOrder::Down).each([&](ecs::Iter& it) {
		auto entView = it.view<ecs::Entity>();
		auto posView = it.view<Position>();
		GAIA_EACH(it) {
			ents.push_back(entView[i]);
			xs.push_back(posView[i].x);
		}
	});

	CHECK(ents.size() == 4);
	CHECK(xs.size() == 4);
	CHECK(ents[0] == root);
	CHECK(ents[1] == a);
	CHECK(ents[2] == c);
	CHECK(ents[3] == b);
	CHECK(xs[0] == doctest::Approx(0.0f));
	CHECK(xs[1] == doctest::Approx(1.0f));
	CHECK(xs[2] == doctest::Approx(3.0f));
	CHECK(xs[3] == doctest::Approx(2.0f));
}

TEST_CASE("Query typed each traversal order multiple components") {
	TestWorld twld;

	auto rel = wld.add();

	auto root = wld.add();
	auto a = wld.add();
	auto b = wld.add();
	auto c = wld.add();

	wld.add<Position>(root, {0, 0, 0});
	wld.add<Position>(a, {1, 0, 0});
	wld.add<Position>(b, {2, 0, 0});
	wld.add<Position>(c, {3, 0, 0});

	wld.add<Scale>(root, {10, 0, 0});
	wld.add<Scale>(a, {11, 0, 0});
	wld.add<Scale>(b, {12, 0, 0});
	wld.add<Scale>(c, {13, 0, 0});

	wld.add(a, {rel, root});
	wld.add(b, {rel, root});
	wld.add(c, {rel, a});

	auto q = wld.query().all<Position>().all<Scale>();
	cnt::darray<ecs::Entity> ents;
	cnt::darray<float> px;
	cnt::darray<float> sx;
	q.order_by(rel, ecs::TravOrder::Down).each([&](ecs::Entity e, const Position& pos, const Scale& scale) {
		ents.push_back(e);
		px.push_back(pos.x);
		sx.push_back(scale.x);
	});

	CHECK(ents.size() == 4);
	CHECK(px.size() == 4);
	CHECK(sx.size() == 4);
	CHECK(ents[0] == root);
	CHECK(ents[1] == a);
	CHECK(ents[2] == c);
	CHECK(ents[3] == b);
	CHECK(px[0] == doctest::Approx(0.0f));
	CHECK(px[1] == doctest::Approx(1.0f));
	CHECK(px[2] == doctest::Approx(3.0f));
	CHECK(px[3] == doctest::Approx(2.0f));
	CHECK(sx[0] == doctest::Approx(10.0f));
	CHECK(sx[1] == doctest::Approx(11.0f));
	CHECK(sx[2] == doctest::Approx(13.0f));
	CHECK(sx[3] == doctest::Approx(12.0f));
}

TEST_CASE("Query typed each traversal order mutable components") {
	TestWorld twld;

	auto rel = wld.add();

	auto root = wld.add();
	auto a = wld.add();
	auto b = wld.add();
	auto c = wld.add();

	wld.add<Position>(root, {0, 0, 0});
	wld.add<Position>(a, {1, 0, 0});
	wld.add<Position>(b, {2, 0, 0});
	wld.add<Position>(c, {3, 0, 0});

	wld.add<Scale>(root, {10, 0, 0});
	wld.add<Scale>(a, {11, 0, 0});
	wld.add<Scale>(b, {12, 0, 0});
	wld.add<Scale>(c, {13, 0, 0});

	wld.add(a, {rel, root});
	wld.add(b, {rel, root});
	wld.add(c, {rel, a});

	auto q = wld.query().all<Position&>().all<Scale>();
	cnt::darray<ecs::Entity> ents;
	q.order_by(rel, ecs::TravOrder::Down).each([&](ecs::Entity e, Position& pos, const Scale& scale) {
		ents.push_back(e);
		pos.x += scale.x;
	});

	CHECK(ents.size() == 4);
	CHECK(ents[0] == root);
	CHECK(ents[1] == a);
	CHECK(ents[2] == c);
	CHECK(ents[3] == b);

	CHECK(wld.get<Position>(root).x == doctest::Approx(10.0f));
	CHECK(wld.get<Position>(a).x == doctest::Approx(12.0f));
	CHECK(wld.get<Position>(b).x == doctest::Approx(14.0f));
	CHECK(wld.get<Position>(c).x == doctest::Approx(16.0f));
}

TEST_CASE("Query entity each traversal order with disabled ancestor barriers") {
	TestWorld twld;

	auto root = wld.add();
	auto child = wld.add();
	auto grandChild = wld.add();

	wld.child(child, root);
	wld.child(grandChild, child);

	wld.add<Position>(child, {0, 0, 0});
	wld.add<Position>(grandChild, {0, 0, 0});

	auto q = wld.query().all<Position>();

	{
		cnt::darr<ecs::Entity> ents;
		q.order_by(ecs::ChildOf, ecs::TravOrder::Down).each([&](ecs::Entity e) {
			ents.push_back(e);
		});

		CHECK(ents.size() == 2);
		CHECK(ents[0] == child);
		CHECK(ents[1] == grandChild);
	}

	// Disable a non-matching parent/root. The subtree should be pruned even though the
	// query input set of Position entities would otherwise stay the same.
	wld.enable(root, false);
	{
		cnt::darr<ecs::Entity> ents;
		q.order_by(ecs::ChildOf, ecs::TravOrder::Down).each([&](ecs::Entity e) {
			ents.push_back(e);
		});

		CHECK(ents.empty());
	}

	wld.enable(root, true);
	wld.enable(child, false);
	{
		cnt::darr<ecs::Entity> ents;
		q.order_by(ecs::ChildOf, ecs::TravOrder::Down).each([&](ecs::Entity e) {
			ents.push_back(e);
		});

		CHECK(ents.empty());
	}
}

TEST_CASE("Query entity traversal order Parent prunes disabled subtree") {
	TestWorld twld;

	auto root = wld.add();
	auto child = wld.add();
	auto grandChild = wld.add();

	wld.add(child, ecs::Pair(ecs::Parent, root));
	wld.add(grandChild, ecs::Pair(ecs::Parent, child));

	wld.add<Position>(child, {0, 0, 0});
	wld.add<Position>(grandChild, {0, 0, 0});

	auto q = wld.query().all<Position>();

	{
		cnt::darr<ecs::Entity> ents;
		q.order_by<ecs::Parent_>(ecs::TravOrder::Down).each([&](ecs::Entity e) {
			ents.push_back(e);
		});

		CHECK(ents.size() == 2);
		CHECK(ents[0] == child);
		CHECK(ents[1] == grandChild);
	}

	wld.enable(root, false);
	{
		cnt::darr<ecs::Entity> ents;
		q.order_by<ecs::Parent_>(ecs::TravOrder::Down).each([&](ecs::Entity e) {
			ents.push_back(e);
		});

		CHECK(ents.empty());
	}

	wld.enable(root, true);
	wld.enable(child, false);
	{
		cnt::darr<ecs::Entity> ents;
		q.order_by<ecs::Parent_>(ecs::TravOrder::Down).each([&](ecs::Entity e) {
			ents.push_back(e);
		});

		CHECK(ents.empty());
	}
}

TEST_CASE("Query depth_order ChildOf orders entities by depth") {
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

	auto depth_of = [&](ecs::Entity entity) {
		uint32_t depth = 0;
		auto curr = entity;
		while (true) {
			const auto parent = wld.target(curr, ecs::ChildOf);
			if (parent == ecs::EntityBad || parent == curr)
				break;
			++depth;
			curr = parent;
		}
		return depth;
	};

	auto q = wld.query().all<Position>().depth_order(ecs::ChildOf);
	cnt::darr<ecs::Entity> ents;
	q.each([&](ecs::Entity e) {
		ents.push_back(e);
	});

	CHECK(ents.size() == 4);
	CHECK(depth_of(ents[0]) == 0);
	CHECK(depth_of(ents[1]) == 1);
	CHECK(depth_of(ents[2]) == 1);
	CHECK(depth_of(ents[3]) == 2);
	CHECK(ents[0] == root);
	CHECK(ents[3] == grandChild);
}

TEST_CASE("Query depth_order ChildOf handles many archetypes at the same depth") {
	TestWorld twld;

	constexpr uint32_t EntityCount = 10000;
	cnt::darray<ecs::Entity> entities;
	entities.reserve(EntityCount);
	GAIA_FOR(EntityCount) {
		const auto entity = wld.add();
		entities.push_back(entity);
		if (i != 0)
			wld.child(entity, entities[(i - 1U) / 4U]);
		wld.add<Position>(entity, {0, 0, 0});
	}

	auto q = wld.query().all<Position>().depth_order(ecs::ChildOf);
	uint32_t visited = 0;
	q.each([&](ecs::Entity) {
		++visited;
	});

	CHECK(visited == EntityCount);
}

TEST_CASE("Query depth_order ChildOf prunes disabled subtree") {
	TestWorld twld;

	auto root = wld.add();
	auto child = wld.add();
	auto grandChild = wld.add();

	wld.child(child, root);
	wld.child(grandChild, child);

	wld.add<Position>(child, {0, 0, 0});
	wld.add<Position>(grandChild, {0, 0, 0});

	auto q = wld.query().all<Position>().depth_order(ecs::ChildOf);

	{
		cnt::darr<ecs::Entity> ents;
		q.each([&](ecs::Entity e) {
			ents.push_back(e);
		});

		CHECK(ents.size() == 2);
		CHECK(ents[0] == child);
		CHECK(ents[1] == grandChild);
		CHECK(q.count() == 2);

		cnt::darr<ecs::Entity> arr;
		q.arr(arr);
		CHECK(arr.size() == 2);
		CHECK(arr[0] == child);
		CHECK(arr[1] == grandChild);
	}

	wld.enable(root, false);
	{
		cnt::darr<ecs::Entity> ents;
		q.each([&](ecs::Entity e) {
			ents.push_back(e);
		});

		CHECK(ents.empty());
		CHECK(q.count() == 0);

		cnt::darr<ecs::Entity> arr;
		q.arr(arr);
		CHECK(arr.empty());

		cnt::darr<ecs::Entity> disabledEnts;
		q.each(
				[&](ecs::Iter& it) {
					auto rows = it.view<ecs::Entity>();
					GAIA_FOR(it.size()) disabledEnts.push_back(rows[i]);
				},
				ecs::Constraints::DisabledOnly);
		CHECK(disabledEnts.size() == 2);
		if (disabledEnts.size() == 2) {
			CHECK(disabledEnts[0] == child);
			CHECK(disabledEnts[1] == grandChild);
		}
		CHECK(q.count(ecs::Constraints::DisabledOnly) == 2);

		cnt::darr<ecs::Entity> disabledArr;
		q.arr(disabledArr, ecs::Constraints::DisabledOnly);
		CHECK(disabledArr.size() == 2);
		if (disabledArr.size() == 2) {
			CHECK(disabledArr[0] == child);
			CHECK(disabledArr[1] == grandChild);
		}
	}

	wld.enable(root, true);
	wld.enable(child, false);
	{
		cnt::darr<ecs::Entity> ents;
		q.each([&](ecs::Entity e) {
			ents.push_back(e);
		});

		CHECK(ents.empty());
		CHECK(q.count() == 0);

		cnt::darr<ecs::Entity> arr;
		q.arr(arr);
		CHECK(arr.empty());

		cnt::darr<ecs::Entity> disabledEnts;
		q.each(
				[&](ecs::Iter& it) {
					auto rows = it.view<ecs::Entity>();
					GAIA_FOR(it.size()) disabledEnts.push_back(rows[i]);
				},
				ecs::Constraints::DisabledOnly);
		CHECK(disabledEnts.size() == 2);
		if (disabledEnts.size() == 2) {
			CHECK(disabledEnts[0] == child);
			CHECK(disabledEnts[1] == grandChild);
		}
		CHECK(q.count(ecs::Constraints::DisabledOnly) == 2);

		cnt::darr<ecs::Entity> disabledArr;
		q.arr(disabledArr, ecs::Constraints::DisabledOnly);
		CHECK(disabledArr.size() == 2);
		if (disabledArr.size() == 2) {
			CHECK(disabledArr[0] == child);
			CHECK(disabledArr[1] == grandChild);
		}
	}
}

TEST_CASE("Query depth_order ChildOf updates after reparent") {
	TestWorld twld;

	auto root = wld.add();
	auto child = wld.add();
	auto grandChild = wld.add();
	auto leaf = wld.add();

	wld.child(child, root);
	wld.child(grandChild, child);
	wld.child(leaf, root);

	wld.add<Position>(root, {0, 0, 0});
	wld.add<Position>(child, {0, 0, 0});
	wld.add<Position>(grandChild, {0, 0, 0});
	wld.add<Position>(leaf, {0, 0, 0});

	auto q = wld.query().all<Position>().depth_order(ecs::ChildOf);
	cnt::darr<ecs::Entity> ents;
	q.each([&](ecs::Entity e) {
		ents.push_back(e);
	});

	CHECK(ents.size() == 4);
	CHECK(ents[0] == root);
	CHECK(ents[3] == grandChild);

	wld.del(grandChild, ecs::Pair(ecs::ChildOf, child));
	wld.add(grandChild, ecs::Pair(ecs::ChildOf, leaf));

	ents.clear();
	q.each([&](ecs::Entity e) {
		ents.push_back(e);
	});

	CHECK(ents.size() == 4);
	CHECK(ents[0] == root);
	CHECK(ents[1] == child);
	CHECK(ents[2] == leaf);
	CHECK(ents[3] == grandChild);
}

TEST_CASE("Query depth_order ChildOf updates when ancestor depth changes") {
	TestWorld twld;

	auto root = wld.add();
	auto parent = wld.add();
	auto sibling = wld.add();
	auto leaf = wld.add();
	auto cousinGrandChild = wld.add();

	wld.child(parent, root);
	wld.child(sibling, root);
	wld.child(leaf, parent);
	wld.child(cousinGrandChild, sibling);

	wld.add<Position>(root, {0, 0, 0});
	wld.add<Position>(parent, {0, 0, 0});
	wld.add<Position>(sibling, {0, 0, 0});
	wld.add<Position>(leaf, {0, 0, 0});
	wld.add<Position>(cousinGrandChild, {0, 0, 0});

	auto q = wld.query().all<Position>().depth_order(ecs::ChildOf);
	cnt::darr<ecs::Entity> ents;
	q.each([&](ecs::Entity e) {
		ents.push_back(e);
	});

	CHECK(ents.size() == 5);
	const bool lastIsDeepDescendant = ents[4] == leaf || ents[4] == cousinGrandChild;
	CHECK(lastIsDeepDescendant);

	wld.del(parent, ecs::Pair(ecs::ChildOf, root));

	ents.clear();
	q.each([&](ecs::Entity e) {
		ents.push_back(e);
	});

	CHECK(ents.size() == 5);
	const bool firstIsRootLevel = ents[0] == root || ents[0] == parent;
	CHECK(firstIsRootLevel);
	CHECK(core::has(ents, leaf));
	CHECK(core::has(ents, cousinGrandChild));

	const auto leafIdx = core::get_index(ents, leaf);
	const auto cousinIdx = core::get_index(ents, cousinGrandChild);
	CHECK(leafIdx != BadIndex);
	CHECK(cousinIdx != BadIndex);
	CHECK(leafIdx < cousinIdx);
}

TEST_CASE("Query depth_order custom relation orders entities by depth") {
	TestWorld twld;

	auto rel = wld.add();

	auto root = wld.add();
	auto childA = wld.add();
	auto childB = wld.add();
	auto grandChild = wld.add();

	wld.add(childA, ecs::Pair(rel, root));
	wld.add(childB, ecs::Pair(rel, root));
	wld.add(grandChild, ecs::Pair(rel, childA));

	wld.add<Position>(root, {0, 0, 0});
	wld.add<Position>(childA, {0, 0, 0});
	wld.add<Position>(childB, {0, 0, 0});
	wld.add<Position>(grandChild, {0, 0, 0});

	auto depth_of = [&](ecs::Entity entity) {
		uint32_t depth = 0;
		auto curr = entity;
		while (true) {
			const auto parent = wld.target(curr, rel);
			if (parent == ecs::EntityBad || parent == curr)
				break;
			++depth;
			curr = parent;
		}
		return depth;
	};

	auto q = wld.query().all<Position>().depth_order(rel);
	cnt::darr<ecs::Entity> ents;
	q.each([&](ecs::Entity e) {
		ents.push_back(e);
	});

	CHECK(ents.size() == 4);
	CHECK(depth_of(ents[0]) == 0);
	CHECK(depth_of(ents[1]) == 1);
	CHECK(depth_of(ents[2]) == 1);
	CHECK(depth_of(ents[3]) == 2);
	CHECK(ents[0] == root);
	CHECK(ents[3] == grandChild);
}

TEST_CASE("Query depth_order DependsOn respects deepest dependency chain") {
	TestWorld twld;

	auto root = wld.add();
	auto depA = wld.add();
	auto depB = wld.add();
	auto node = wld.add();

	wld.add(depA, ecs::Pair(ecs::DependsOn, root));
	wld.add(depB, ecs::Pair(ecs::DependsOn, depA));
	wld.add(node, ecs::Pair(ecs::DependsOn, root));
	wld.add(node, ecs::Pair(ecs::DependsOn, depB));

	wld.add<Position>(root, {0, 0, 0});
	wld.add<Position>(depA, {0, 0, 0});
	wld.add<Position>(depB, {0, 0, 0});
	wld.add<Position>(node, {0, 0, 0});

	cnt::darr<ecs::Entity> ents;
	wld.query().all<Position>().depth_order(ecs::DependsOn).each([&](ecs::Entity e) {
		ents.push_back(e);
	});

	CHECK(ents.size() == 4);
	CHECK(ents[0] == root);
	CHECK(ents[1] == depA);
	CHECK(ents[2] == depB);
	CHECK(ents[3] == node);
}

TEST_CASE("Query depth_order DependsOn updates after dependency rewiring") {
	TestWorld twld;

	auto root = wld.add();
	auto depA = wld.add();
	auto depB = wld.add();
	auto node = wld.add();

	wld.add(depA, ecs::Pair(ecs::DependsOn, root));
	wld.add(depB, ecs::Pair(ecs::DependsOn, depA));
	wld.add(node, ecs::Pair(ecs::DependsOn, root));
	wld.add(node, ecs::Pair(ecs::DependsOn, depB));

	wld.add<Position>(root, {0, 0, 0});
	wld.add<Position>(depA, {0, 0, 0});
	wld.add<Position>(depB, {0, 0, 0});
	wld.add<Position>(node, {0, 0, 0});

	auto q = wld.query().all<Position>().depth_order(ecs::DependsOn);
	cnt::darr<ecs::Entity> ents;
	q.each([&](ecs::Entity e) {
		ents.push_back(e);
	});

	CHECK(ents.size() == 4);
	CHECK(ents[0] == root);
	CHECK(ents[1] == depA);
	CHECK(ents[2] == depB);
	CHECK(ents[3] == node);

	wld.del(node, ecs::Pair(ecs::DependsOn, depB));

	ents.clear();
	q.each([&](ecs::Entity e) {
		ents.push_back(e);
	});

	CHECK(ents.size() == 4);
	CHECK(ents[0] == root);
	CHECK(ents[1] == depA);
	CHECK(ents[2] == node);
	CHECK(ents[3] == depB);
}

TEST_CASE("Query depth_order handles non-adjacent relation pairs") {
	TestWorld twld;

	const auto otherRel = wld.add();
	const auto root = wld.add();
	const auto otherTarget = wld.add();
	const auto depA = wld.add();
	const auto depB = wld.add();
	const auto node = wld.add();
	CHECK(root.id() < otherTarget.id());
	CHECK(otherTarget.id() < depB.id());

	wld.add(depA, ecs::Pair(ecs::DependsOn, root));
	wld.add(depB, ecs::Pair(ecs::DependsOn, depA));
	wld.add(node, ecs::Pair(ecs::DependsOn, root));
	wld.add(node, ecs::Pair(otherRel, otherTarget));
	wld.add(node, ecs::Pair(ecs::DependsOn, depB));

	wld.add<Position>(root, {0, 0, 0});
	wld.add<Position>(depA, {0, 0, 0});
	wld.add<Position>(depB, {0, 0, 0});
	wld.add<Position>(node, {0, 0, 0});

	const auto* pNodeArch = ecs::world_entity_archetype(wld, node);
	CHECK(pNodeArch != nullptr);
	if (pNodeArch != nullptr) {
		const auto nodeIds = pNodeArch->ids_view();
		const auto depIndices = pNodeArch->pair_rel_indices(ecs::DependsOn);
		CHECK(depIndices.size() == 2);
		if (depIndices.size() == 2) {
			CHECK(depIndices[0] > 0);
			CHECK(depIndices[1] > depIndices[0] + 1);
			CHECK(wld.get(nodeIds[depIndices[0]].gen()) == root);
			CHECK(wld.get(nodeIds[depIndices[1]].gen()) == depB);
		}
	}

	auto q = wld.query().all<Position>().depth_order(ecs::DependsOn);
	cnt::darr<ecs::Entity> ents;
	q.each([&](ecs::Entity e) {
		ents.push_back(e);
	});

	CHECK(ents.size() == 4);
	if (ents.size() == 4) {
		CHECK(ents[0] == root);
		CHECK(ents[1] == depA);
		CHECK(ents[2] == depB);
		CHECK(ents[3] == node);
	}

	wld.del(node, ecs::Pair(ecs::DependsOn, depB));

	ents.clear();
	q.each([&](ecs::Entity e) {
		ents.push_back(e);
	});

	CHECK(ents.size() == 4);
	if (ents.size() == 4) {
		CHECK(ents[0] == root);
		CHECK(ents[1] == depA);
		CHECK(ents[2] == node);
		CHECK(ents[3] == depB);
	}
}

TEST_CASE("Traversal relation semantics are explicit") {
	TestWorld twld;

	CHECK(wld.relation_is_hierarchy(ecs::ChildOf));
	CHECK(wld.relation_is_fragmenting(ecs::ChildOf));
	CHECK(wld.relation_is_fragmenting_hierarchy(ecs::ChildOf));
	CHECK(wld.relation_supports_depth_order(ecs::ChildOf));
	CHECK(wld.relation_depth_order_prunes_disabled_subtrees(ecs::ChildOf));

	CHECK(wld.relation_is_hierarchy(ecs::Parent));
	CHECK(!wld.relation_is_fragmenting(ecs::Parent));
	CHECK(!wld.relation_is_fragmenting_hierarchy(ecs::Parent));
	CHECK(!wld.relation_supports_depth_order(ecs::Parent));
	CHECK(!wld.relation_depth_order_prunes_disabled_subtrees(ecs::Parent));

	CHECK(!wld.relation_is_hierarchy(ecs::DependsOn));
	CHECK(wld.relation_is_fragmenting(ecs::DependsOn));
	CHECK(!wld.relation_is_fragmenting_hierarchy(ecs::DependsOn));
	CHECK(wld.relation_supports_depth_order(ecs::DependsOn));
	CHECK(!wld.relation_depth_order_prunes_disabled_subtrees(ecs::DependsOn));
}
