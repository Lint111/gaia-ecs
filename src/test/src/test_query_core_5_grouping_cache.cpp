#include "test_common.h"

TEST_CASE("Query - each_walk clears cached runs when empty and survives empty chunk deletion") {
	auto run_case = [](bool useCached) {
		// 1. Transition non-empty -> empty via deletion, immediately and after del_empty_chunks() frees chunks.
		{
			TestWorld twld;

			const auto root = wld.add();
			const auto child = wld.add();
			wld.add<Position>(root, {1.0f, 2.0f, 3.0f});
			wld.add<Position>(child, {4.0f, 5.0f, 6.0f});
			wld.child(child, root);

			auto qIter = useCached ? wld.query().all<Position>() : wld.uquery().all<Position>();
			auto qTyped = useCached ? wld.query().all<Position>() : wld.uquery().all<Position>();
			auto qAfterGc = useCached ? wld.query().all<Position>() : wld.uquery().all<Position>();

			auto count_iter = [](auto& q) {
				uint32_t total = 0;
				q.each_walk(
						[&](ecs::Iter& it) {
							const auto pos = it.view<Position>();
							GAIA_EACH(it) {
								(void)pos[i];
								++total;
							}
						},
						ecs::ChildOf);
				return total;
			};

			auto count_typed = [](auto& q) {
				uint32_t total = 0;
				q.each_walk(
						[&](const Position& p) {
							(void)p;
							++total;
						},
						ecs::ChildOf);
				return total;
			};

			CHECK(count_iter(qIter) == 2);
			CHECK(count_typed(qTyped) == 2);
			CHECK(count_typed(qAfterGc) == 2);

			// Delete all matching entities.
			wld.del(child);
			wld.del(root);
			wld.update();

			// Immediately empty: cachedRuns must be cleared and not replayed.
			CHECK(count_iter(qIter) == 0);
			CHECK(count_typed(qTyped) == 0);

			// Pump world updates past chunk lifespan so del_empty_chunks() frees the emptied chunks.
			const auto versionBeforeChunkGc = ecs::world_version(wld);
			GAIA_FOR(ecs::ChunkHeader::MAX_CHUNK_LIFESPAN + 2) {
				wld.update();
			}
			CHECK(ecs::world_version(wld) != versionBeforeChunkGc);

			// Must safely return 0 even on a query whose cachedRuns still pointed at the freed chunk.
			CHECK(count_iter(qIter) == 0);
			CHECK(count_typed(qTyped) == 0);
			CHECK(count_typed(qAfterGc) == 0);

			// Re-populate and verify walk caches recover cleanly.
			const auto fresh = wld.add();
			wld.add<Position>(fresh, {7.0f, 8.0f, 9.0f});
			CHECK(count_iter(qIter) == 1);
			CHECK(count_typed(qTyped) == 1);
			CHECK(count_typed(qAfterGc) == 1);
		}

		// 2. Transition non-empty -> empty via disabled ancestor barrier.
		{
			TestWorld twld;

			const auto root = wld.add();
			const auto child = wld.add();
			wld.add<Position>(child, {10.0f, 20.0f, 30.0f});
			wld.child(child, root);

			auto qIter = useCached ? wld.query().all<Position>() : wld.uquery().all<Position>();
			auto qTyped = useCached ? wld.query().all<Position>() : wld.uquery().all<Position>();

			auto run_iter = [&](auto& q) {
				uint32_t cnt = 0;
				q.each_walk(
						[&](ecs::Iter& it) {
							cnt += it.size();
						},
						ecs::ChildOf);
				return cnt;
			};

			auto run_typed = [&](auto& q) {
				uint32_t cnt = 0;
				q.each_walk(
						[&](const Position& p) {
							(void)p;
							++cnt;
						},
						ecs::ChildOf);
				return cnt;
			};

			CHECK(run_iter(qIter) == 1);
			CHECK(run_typed(qTyped) == 1);

			wld.enable(root, false);
			CHECK(run_iter(qIter) == 0);
			CHECK(run_typed(qTyped) == 0);

			wld.enable(root, true);
			CHECK(run_iter(qIter) == 1);
			CHECK(run_typed(qTyped) == 1);
		}

		// 3. Same matching entities after archetype migration + old chunk freed (AcceptAll sameInput path).
		{
			TestWorld twld;

			const auto e = wld.add();
			wld.add<Position>(e, {3.0f, 4.0f, 5.0f});

			auto q = useCached ? wld.query().all<Position>() : wld.uquery().all<Position>();
			auto sum_x = [&]() {
				float sum = 0.0f;
				q.each_walk(
						[&](const Position& p) {
							sum += p.x;
						},
						ecs::ChildOf, ecs::TravOrder::Down, ecs::Constraints::AcceptAll);
				return sum;
			};

			CHECK(sum_x() == doctest::Approx(3.0f));

			// Move e to a new archetype and free the old Position-only chunk.
			wld.add<Scale>(e, {1.0f, 1.0f, 1.0f});
			GAIA_FOR(ecs::ChunkHeader::MAX_CHUNK_LIFESPAN + 2) {
				wld.update();
			}

			CHECK(sum_x() == doctest::Approx(3.0f));
		}

		// 4. Direct chunk cache and direct seed runs stay valid across empty chunk deletion.
		{
			TestWorld twld;

			const auto base = wld.add();
			const auto derived = wld.add();
			wld.add<Position>(derived, {9.0f, 1.0f, 2.0f});
			wld.as(derived, base);

			auto qDirect = useCached ? wld.query().all<Position>() : wld.uquery().all<Position>();
			auto qSeed = useCached ? wld.query().all<Position>().is(base) : wld.uquery().all<Position>().is(base);

			auto count_pos = [](auto& q) {
				uint32_t cnt = 0;
				q.each([&](const Position& p) {
					(void)p;
					++cnt;
				});
				return cnt;
			};

			CHECK(count_pos(qDirect) == 1);
			CHECK(count_pos(qSeed) == 1);

			wld.del(derived);
			wld.update();
			GAIA_FOR(ecs::ChunkHeader::MAX_CHUNK_LIFESPAN + 2) {
				wld.update();
			}

			CHECK(count_pos(qDirect) == 0);
			CHECK(count_pos(qSeed) == 0);
		}
	};

	SUBCASE("Cached") {
		run_case(true);
	}
	SUBCASE("Uncached") {
		run_case(false);
	}
}
namespace {
	struct SrcDfTag {};
	struct SrcDfData {
		int v = 0;
	};
	struct SrcSparseData {
		GAIA_STORAGE(Sparse);
		int v = 0;
	};
	struct SrcInhBase {
		GAIA_INHERITABLE();
		int hp = 0;
	};
	struct SrcInhDerived {
		int hp = 0;
		int armor = 0;
	};
	struct SrcInheritTag {};
} // namespace

TEST_CASE("Query - src terms match non-fragmenting, inherited, is, in, and direct membership") {
	auto run_case = [](bool useCached) {
		TestWorld twld;
		auto make_query = [&](ecs::World& world) {
			return useCached ? world.query() : world.uquery();
		};

		const auto dfTag = wld.add<SrcDfTag>().entity;
		wld.add(dfTag, ecs::DontFragment);
		const auto dfData = wld.add<SrcDfData>().entity;
		wld.add(dfData, ecs::DontFragment);
		(void)wld.add<SrcSparseData>();
		const auto nfRel = wld.add();
		wld.add(nfRel, ecs::Exclusive);
		wld.add(nfRel, ecs::DontFragment);
		const auto relTgt = wld.add();
		const auto inheritTag = wld.add<SrcInheritTag>().entity;
		wld.add(inheritTag, ecs::Pair(ecs::OnInstantiate, ecs::Inherit));

		const auto baseComp = wld.add<SrcInhBase>().entity;
		const auto derivedComp = wld.add<SrcInhDerived>().entity;
		wld.as(derivedComp, baseComp);

		const auto root = wld.add();
		const auto mid = wld.add();
		const auto src = wld.add();
		const auto parent = wld.add();
		wld.as(mid, root);
		wld.as(src, mid);
		wld.add<SrcInheritTag>(mid);
		wld.add<SrcInhDerived>(src, {12, 3});
		wld.child(src, parent);

		const auto item = wld.add();
		wld.add<Position>(item, {1.0f, 2.0f, 3.0f});

		// Cached and uncached src() queries see DontFragment tags/payloads and sparse components on src.
		auto qDfTag = make_query(wld).all<Position>().all<SrcDfTag>(ecs::QueryTermOptions{}.src(src));
		auto qDfData = make_query(wld).all<Position>().all<SrcDfData>(ecs::QueryTermOptions{}.src(src));
		auto qSparseData = make_query(wld).all<Position>().all<SrcSparseData>(ecs::QueryTermOptions{}.src(src));
		auto qDfOnlySrc = make_query(wld).all<SrcDfTag>(ecs::QueryTermOptions{}.src(src));
		CHECK(qDfTag.count() == 0);
		CHECK(qDfData.count() == 0);
		CHECK(qSparseData.count() == 0);
		CHECK(qDfOnlySrc.count() == 0);

		wld.add<SrcDfTag>(src);
		wld.add<SrcDfData>(src, {42});
		wld.add<SrcSparseData>(src, {99});
		CHECK(qDfTag.count() == 1);
		CHECK(qDfData.count() == 1);
		CHECK(qSparseData.count() == 1);
		CHECK(qDfOnlySrc.count() > 0);
		expect_exact_entities(qDfTag, {item});
		expect_exact_entities(qDfData, {item});
		expect_exact_entities(qSparseData, {item});

		wld.del<SrcDfTag>(src);
		CHECK(qDfTag.count() == 0);
		CHECK(qDfOnlySrc.count() == 0);

		// Non-fragmenting exclusive relations on src match exact pairs and wildcards.
		auto qNfRelExact = make_query(wld).all<Position>().all(ecs::Pair(nfRel, relTgt), ecs::QueryTermOptions{}.src(src));
		auto qNfRelWildcard =
				make_query(wld).all<Position>().all(ecs::Pair(nfRel, ecs::All), ecs::QueryTermOptions{}.src(src));
		CHECK(qNfRelExact.count() == 0);
		CHECK(qNfRelWildcard.count() == 0);

		wld.add(src, ecs::Pair(nfRel, relTgt));
		CHECK(qNfRelExact.count() == 1);
		CHECK(qNfRelWildcard.count() == 1);
		wld.del(src, ecs::Pair(nfRel, relTgt));
		CHECK(qNfRelExact.count() == 0);
		CHECK(qNfRelWildcard.count() == 0);

		// Component inheritance and OnInstantiate(Inherit) + direct() on src.
		auto qInhBase = make_query(wld).all<Position>().all<SrcInhBase>(ecs::QueryTermOptions{}.src(src));
		auto qInherited = make_query(wld).all<Position>().all<SrcInheritTag>(ecs::QueryTermOptions{}.src(src));
		auto qInheritedDirect =
				make_query(wld).all<Position>().all<SrcInheritTag>(ecs::QueryTermOptions{}.src(src).direct());
		auto qBaseDirect = make_query(wld).all<Position>().all<SrcInheritTag>(ecs::QueryTermOptions{}.src(mid).direct());
		CHECK(qInhBase.count() == 1);
		CHECK(qInherited.count() == 1);
		CHECK(qInheritedDirect.count() == 0);
		CHECK(qBaseDirect.count() == 1);

		// Cached inherited src() invalidation when base gains or loses the inherited component.
		wld.del<SrcInheritTag>(mid);
		CHECK(qInherited.count() == 0);
		wld.add<SrcInheritTag>(mid);
		CHECK(qInherited.count() == 1);

		// is(), in(), and direct() on (Is, target) over src.
		CHECK(make_query(wld)
							.all<Position>()
							.all(ecs::Pair(ecs::Is, root), ecs::QueryTermOptions{}.src(src))
							.count() == 1);
		CHECK(make_query(wld)
							.all<Position>()
							.all(ecs::Pair(ecs::Is, src), ecs::QueryTermOptions{}.src(src))
							.count() == 1);
		CHECK(make_query(wld)
							.all<Position>()
							.all(ecs::Pair(ecs::Is, root), ecs::QueryTermOptions{}.src(src).direct())
							.count() == 0);
		CHECK(make_query(wld)
							.all<Position>()
							.all(ecs::Pair(ecs::Is, mid), ecs::QueryTermOptions{}.src(src).direct())
							.count() == 1);
		CHECK(make_query(wld)
							.all<Position>()
							.all(ecs::Pair(ecs::Is, root), ecs::QueryTermOptions{}.src(src).in())
							.count() == 1);
		CHECK(make_query(wld)
							.all<Position>()
							.all(ecs::Pair(ecs::Is, src), ecs::QueryTermOptions{}.src(src).in())
							.count() == 0);

		// Src traversal matches DontFragment components owned by traversed ancestors.
		wld.add<SrcDfTag>(parent);
		CHECK(make_query(wld)
							.all<Position>()
							.all<SrcDfTag>(ecs::QueryTermOptions{}.src(src).trav_parent())
							.count() == 1);
	};

	SUBCASE("Cached") {
		run_case(true);
	}
	SUBCASE("Uncached") {
		run_case(false);
	}
}

TEST_CASE("Query - cost-reordered variable OR terms evaluate remaining terms in final OR check") {
	auto run_case = [](bool useCached) {
		TestWorld twld;
		auto make_query = [&](ecs::World& world) {
			return useCached ? world.query() : world.uquery();
		};

		const auto relBind = wld.add();
		const auto relOrHi = wld.add();
		const auto relOrLo = wld.add();
		const auto relAny = wld.add();
		const auto targetA = wld.add();
		const auto targetB = wld.add();
		const auto fixedSrc = wld.add();

		wld.add(fixedSrc, ecs::Pair(relOrHi, targetA));

		// Matching entity: binds $x = targetA via relBind; misses (relOrLo, targetA) on self,
		// so Var_Term_Or_Check clears sorted index 0 and relies on Var_Final_Or_Check for or[0] on fixedSrc.
		// Including an any_ variable term forces SelectOr -> Var_Term_Or_Check rather than skipping straight to
		// maybeFinalizePc.
		const auto eMatch = wld.add();
		wld.add(eMatch, ecs::Pair(relBind, targetA));

		// Non-matching entity: binds $x = targetB; misses both OR branches.
		const auto eMiss = wld.add();
		wld.add(eMiss, ecs::Pair(relBind, targetB));

		// Entity with two candidates for $x: first candidate fails both OR branches, second matches via or[0].
		const auto eBacktrackMatch = wld.add();
		wld.add(eBacktrackMatch, ecs::Pair(relBind, targetB));
		wld.add(eBacktrackMatch, ecs::Pair(relBind, targetA));

		auto q = make_query(wld)
								 .all(ecs::Pair(relBind, ecs::Var0))
								 .or_(ecs::Pair(relOrHi, ecs::Var0), ecs::QueryTermOptions{}.src(fixedSrc))
								 .or_(ecs::Pair(relOrLo, ecs::Var0))
								 .any(ecs::Pair(relAny, ecs::Var0));

		CHECK(q.count() == 2);
		expect_exact_entities(q, {eMatch, eBacktrackMatch});

		// Trigger the same SelectOr -> Var_Term_Or_Check path without any_, via another OR branch
		// referencing an unbound variable so (orVarMask & ~vars.mask) != 0.
		const auto relOrExtraVar = wld.add();
		auto qMultiVarOr = make_query(wld)
													 .all(ecs::Pair(relBind, ecs::Var0))
													 .or_(ecs::Pair(relOrHi, ecs::Var0), ecs::QueryTermOptions{}.src(fixedSrc))
													 .or_(ecs::Pair(relOrLo, ecs::Var0))
													 .or_(ecs::Pair(relOrExtraVar, ecs::Var1));

		CHECK(qMultiVarOr.count() == 2);
		expect_exact_entities(qMultiVarOr, {eMatch, eBacktrackMatch});
	};

	SUBCASE("Cached") {
		run_case(true);
	}
	SUBCASE("Uncached") {
		run_case(false);
	}
}
namespace {
	struct ReorderedWriteDfTag {
		GAIA_STORAGE(DontFragment);
	};
} // namespace

TEST_CASE("Query - reordered typed callback parameters finalize writes on the written component") {
	auto sortPosX = []([[maybe_unused]] const ecs::World& world, const void* a, const void* b) {
		const auto& lhs = *static_cast<const Position*>(a);
		const auto& rhs = *static_cast<const Position*>(b);
		return lhs.x < rhs.x ? -1 : (lhs.x > rhs.x ? 1 : 0);
	};

	auto run_case = [&](bool useCached) {
		TestWorld twld;
		auto make_query = [&](ecs::World& world) {
			return useCached ? world.query() : world.uquery();
		};

		constexpr uint32_t N = 4;
		GAIA_FOR(N) {
			const auto e = wld.add();
			wld.add<Position>(e, {(float)(N - i), 0.0f, 0.0f});
			wld.add<Acceleration>(e, {1.0f, 0.0f, 0.0f});
			wld.add<ReorderedWriteDfTag>(e);
		}

		// Prime changed queries so initial creation is consumed.
		auto qChangedPos = wld.query().all<Position>().changed<Position>();
		auto qChangedAcc = wld.query().all<Acceleration>().changed<Acceleration>();
		qChangedPos.each([](ecs::Entity) {});
		qChangedAcc.each([](ecs::Entity) {});
		CHECK(qChangedPos.count() == 0);
		CHECK(qChangedAcc.count() == 0);

		uint32_t posSets = 0;
		uint32_t accSets = 0;
		wld.observer().event(ecs::ObserverEvent::OnSet).all<Position>().on_each([&](ecs::Iter& it) {
			posSets += it.size();
		});
		wld.observer().event(ecs::ObserverEvent::OnSet).all<Acceleration>().on_each([&](ecs::Iter& it) {
			accSets += it.size();
		});

		auto verify_write = [&](uint32_t expectedAccSets) {
			CHECK(posSets == 0);
			CHECK(accSets == expectedAccSets);
			CHECK(qChangedPos.count() == 0);
			CHECK(qChangedAcc.count() == N);
			qChangedAcc.each([](ecs::Entity) {});
			CHECK(qChangedAcc.count() == 0);
		};

		// Parallel execution with reversed callback parameter order: (Acceleration&, const Position&)
		make_query(wld).all<Position>().all<Acceleration&>().each(
				[](Acceleration& a, const Position& p) {
					a.x += p.x;
				},
				ecs::QueryExecType::Parallel);
		verify_write(N);

		// Parallel execution with leading Entity parameter: (Entity, Acceleration&, const Position&)
		make_query(wld).all<Position>().all<Acceleration&>().each(
				[](ecs::Entity, Acceleration& a, const Position& p) {
					a.x += p.x;
				},
				ecs::QueryExecType::Parallel);
		verify_write(2 * N);

		// Mapped execution (.any<Scale>()) with reversed parameter order
		make_query(wld).all<Position>().all<Acceleration&>().any<Scale>().each(
				[](Acceleration& a, const Position& p) {
					a.x += p.x;
				});
		verify_write(3 * N);

		// Sorted execution with reversed parameter order
		make_query(wld).all<Position>().all<Acceleration&>().sort_by<Position>(sortPosX).each(
				[](Acceleration& a, const Position& p) {
					a.x += p.x;
				});
		verify_write(4 * N);

		// EntitySeed execution (.all<ReorderedWriteDfTag>()) with reversed parameter order
		make_query(wld).all<ReorderedWriteDfTag>().all<Position>().all<Acceleration&>().each(
				[](Acceleration& a, const Position& p) {
					a.x += p.x;
				});
		verify_write(5 * N);
	};

	SUBCASE("Cached") {
		run_case(true);
	}
	SUBCASE("Uncached") {
		run_case(false);
	}
}

struct ChainVarRelOne {};
struct ChainVarRelTwo {};

TEST_CASE("Query - chained string add() calls allocate distinct variable slots without aliasing") {
	auto run_case = [](bool useCached) {
		TestWorld twld;
		auto make_query = [&](ecs::World& world) {
			return useCached ? world.query() : world.uquery();
		};

		const auto relOne = wld.add<ChainVarRelOne>().entity;
		const auto relTwo = wld.add<ChainVarRelTwo>().entity;

		const auto tgtA = wld.add();
		const auto tgtB = wld.add();

		const auto eDistinct = wld.add();
		wld.add(eDistinct, ecs::Pair(relOne, tgtA));
		wld.add(eDistinct, ecs::Pair(relTwo, tgtB));

		const auto eSame = wld.add();
		wld.add(eSame, ecs::Pair(relOne, tgtA));
		wld.add(eSame, ecs::Pair(relTwo, tgtA));

		// Chained distinct variables ($a and $b) must map to distinct variable slots.
		auto qDistinct = make_query(wld).add("(ChainVarRelOne, $a)").add("(ChainVarRelTwo, $b)");
		CHECK(qDistinct.count() == 2);
		expect_exact_entities(qDistinct, {eDistinct, eSame});

		// Reusing $a across chained add() calls must share the same variable slot.
		auto qShared = make_query(wld).add("(ChainVarRelOne, $a)").add("(ChainVarRelTwo, $a)");
		CHECK(qShared.count() == 1);
		expect_exact_entities(qShared, {eSame});

		// Pre-bound Var0 via set_var must not be aliased by a subsequent string variable allocation.
		auto qPreBound = make_query(wld).all(ecs::Pair(relOne, ecs::Var0)).set_var(ecs::Var0, tgtA).add("(ChainVarRelTwo, $b)");
		CHECK(qPreBound.count() == 2);
		expect_exact_entities(qPreBound, {eDistinct, eSame});

		qPreBound.set_var("b", tgtB);
		CHECK(qPreBound.count() == 1);
		expect_exact_entities(qPreBound, {eDistinct});
	};

	SUBCASE("Cached") {
		run_case(true);
	}
	SUBCASE("Uncached") {
		run_case(false);
	}
}

TEST_CASE("Query - mutating a query after execution invalidates direct-seed run cache and releases old cache refcount") {
	auto run_case = [](bool useCached) {
		TestWorld twld;
		auto make_query = [&](ecs::World& world) {
			return useCached ? world.query().scope(ecs::QueryCacheScope::Shared) : world.uquery();
		};

		const auto base = wld.add();
		const auto tag = wld.add();
		const auto eKeep = wld.add();
		const auto eTagged = wld.add();
		wld.as(eKeep, base);
		wld.as(eTagged, base);
		wld.add(eTagged, tag);

		// Keep a sibling shared query alive so we can directly observe refcount release on mutation.
		auto qSibling = wld.query().scope(ecs::QueryCacheScope::Shared).is(base);
		auto& siblingInfo = qSibling.fetch();
		CHECK(siblingInfo.refs() == 1);

		auto q = make_query(wld).is(base);
		cnt::darray<ecs::Entity> seen;
		q.each([&](ecs::Entity e) {
			seen.push_back(e);
		});
		CHECK(seen.size() == 3);
		CHECK(core::has(seen, base));
		CHECK(core::has(seen, eKeep));
		CHECK(core::has(seen, eTagged));
		if (useCached)
			CHECK(siblingInfo.refs() == 2);

		// Execute a second time to ensure direct-seed run cache is populated and active.
		seen.clear();
		q.each([&](ecs::Entity e) {
			seen.push_back(e);
		});
		CHECK(seen.size() == 3);

		// Mutate the query after execution: must invalidate direct-seed cache, preserve is(base),
		// apply no(tag), and release the previous cached QueryInfo reference.
		q.no(tag);
		if (useCached)
			CHECK(siblingInfo.refs() == 1);

		seen.clear();
		q.each([&](ecs::Entity e) {
			seen.push_back(e);
		});
		CHECK(seen.size() == 2);
		CHECK(core::has(seen, base));
		CHECK(core::has(seen, eKeep));
		CHECK_FALSE(core::has(seen, eTagged));
		CHECK(q.count() == 2);

		// Mutating cache policy/scope after execution must also preserve authored terms and release refcount.
		if (useCached) {
			auto qSwitch = wld.query().scope(ecs::QueryCacheScope::Shared).is(base);
			CHECK(qSwitch.count() == 3);
			CHECK(siblingInfo.refs() == 2);

			qSwitch.kind(ecs::QueryCacheKind::None);
			CHECK(siblingInfo.refs() == 1);
			CHECK(qSwitch.count() == 3);
			expect_exact_entities(qSwitch, {base, eKeep, eTagged});
		}
	};

	SUBCASE("Cached") {
		run_case(true);
	}
	SUBCASE("Uncached") {
		run_case(false);
	}
}

TEST_CASE("Query - Shared cache canonical readWriteMask") {
	TestWorld twld;
	const auto e = wld.add();
	wld.add<Position>(e, {1, 2, 3});
	wld.add<Acceleration>(e, {4, 5, 6});

	auto q1 = wld.query().scope(ecs::QueryCacheScope::Shared).all<Position&>().all<Acceleration>();
	auto q2 = wld.query().scope(ecs::QueryCacheScope::Shared).all<Acceleration>().all<Position&>();
	auto q3 = wld.query().scope(ecs::QueryCacheScope::Shared).all<Position>().all<Acceleration&>();
	CHECK(q1.count() == 1);
	CHECK(q2.count() == 1);
	CHECK(q3.count() == 1);

	const auto& info1 = q1.fetch();
	const auto& info2 = q2.fetch();
	const auto& info3 = q3.fetch();
	CHECK(&info1 == &info2);
	CHECK(&info1 != &info3);
}

TEST_CASE("Query - Wildcard pair followed by tag") {
	TestWorld twld;
	const auto rel = wld.add();
	const auto tgt = wld.add();
	const auto tagAfterPair = wld.add();

	const auto eWildcard = wld.add();
	wld.add(eWildcard, ecs::Pair(rel, tgt));
	wld.add(eWildcard, tagAfterPair);

	auto qWild = wld.query().all(ecs::Pair(rel, ecs::All)).all(tagAfterPair);
	CHECK(qWild.count() == 1);
	expect_exact_entities(qWild, {eWildcard});
}

TEST_CASE("Query - Mixed variable and non-variable OR") {
	TestWorld twld;
	const auto rel = wld.add();
	const auto tgt = wld.add();
	const auto tag = wld.add();

	const auto eBoth = wld.add();
	wld.add(eBoth, ecs::Pair(rel, tgt));
	wld.add(eBoth, tag);

	const auto ePosOnly = wld.add();
	wld.add<Position>(ePosOnly, {1, 2, 3});

	const auto eRelOnly = wld.add();
	wld.add(eRelOnly, ecs::Pair(rel, tgt));

	const auto eNeither = wld.add();
	wld.add<Acceleration>(eNeither, {1, 2, 3});

	auto qMixedOr = wld.query().or_<Position>().or_(ecs::Pair(rel, ecs::Var0));
	CHECK(qMixedOr.count() == 3);
	expect_exact_entities(qMixedOr, {eBoth, ePosOnly, eRelOnly});
}

TEST_CASE("Query - sort_by with group_by and group_id") {
	TestWorld twld;
	const auto grpRel = wld.add();
	const auto gA = wld.add();
	const auto gB = wld.add();

	const auto a1 = wld.add();
	wld.add<Position>(a1, {30.0f, 0.0f, 0.0f});
	wld.add(a1, ecs::Pair(grpRel, gA));
	const auto a2 = wld.add();
	wld.add<Position>(a2, {10.0f, 0.0f, 0.0f});
	wld.add(a2, ecs::Pair(grpRel, gA));
	const auto a3 = wld.add();
	wld.add<Position>(a3, {20.0f, 0.0f, 0.0f});
	wld.add(a3, ecs::Pair(grpRel, gA));

	const auto b1 = wld.add();
	wld.add<Position>(b1, {5.0f, 0.0f, 0.0f});
	wld.add(b1, ecs::Pair(grpRel, gB));

	auto q = wld.query()
							 .all<Position>()
							 .group_by(grpRel)
							 .sort_by<Position>([](const ecs::World&, const void* lhs, const void* rhs) {
								 const auto& p0 = *static_cast<const Position*>(lhs);
								 const auto& p1 = *static_cast<const Position*>(rhs);
								 return p0.x < p1.x ? -1 : (p0.x > p1.x ? 1 : 0);
							 });

	cnt::darray<float> xs;
	cnt::darray<ecs::GroupId> seenGroups;
	q.group_id(gA).each([&](ecs::Iter& it) {
		seenGroups.push_back(it.group_id());
		const auto pv = it.view<Position>();
		GAIA_EACH(it) xs.push_back(pv[i].x);
	});
	CHECK(xs.size() == 3);
	CHECK(xs[0] == 10.0f);
	CHECK(xs[1] == 20.0f);
	CHECK(xs[2] == 30.0f);
	CHECK_FALSE(seenGroups.empty());
	for (auto gid: seenGroups)
		CHECK(gid == gA.id());
}

TEST_CASE("Query - Direct-seeded count and changed() updates") {
	TestWorld twld;
	const auto tagA = wld.add();
	const auto tagB = wld.add();
	const auto parent = wld.add();

	const auto e1 = wld.add();
	wld.add<Position>(e1, {1, 0, 0});
	wld.add(e1, tagA);
	wld.parent(e1, parent);

	const auto e2 = wld.add();
	wld.add<Position>(e2, {2, 0, 0});
	wld.add(e2, tagB);
	wld.parent(e2, parent);

	const auto eDisabled = wld.add();
	wld.add<Position>(eDisabled, {3, 0, 0});
	wld.parent(eDisabled, parent);
	wld.enable(eDisabled, false);

	// Direct-seeded non-fragmenting Parent query across multiple archetypes
	auto qDirect = wld.query().all<Position&>().all(ecs::Pair(ecs::Parent, parent));
	CHECK(qDirect.count() == 2);

	// Direct-seeded write must advance worldVersion so changed<Position>() sees it
	auto qChanged = wld.query().all<Position>().changed<Position>();
	uint32_t changedSeen = 0;
	qChanged.each([&](const Position&) {
		++changedSeen;
	});
	CHECK(changedSeen == 2);
	changedSeen = 0;
	qChanged.each([&](const Position&) {
		++changedSeen;
	});
	CHECK(changedSeen == 0);
	qDirect.each([](Position& p) {
		p.x += 10.0f;
	});
	qChanged.each([&](const Position&) {
		++changedSeen;
	});
	CHECK(changedSeen == 2);
}

TEST_CASE("Query - Compound observer skips disabled entities") {
	TestWorld twld;
	const auto e1 = wld.add();
	wld.add<Position>(e1, {1, 0, 0});

	const auto eDisabled = wld.add();
	wld.add<Position>(eDisabled, {2, 0, 0});
	wld.enable(eDisabled, false);

	uint32_t hits = 0;
	wld.observer().event(ecs::ObserverEvent::OnAdd).all<Position>().all<Acceleration>().on_each([&](ecs::Iter&) {
		++hits;
	});
	wld.add<Acceleration>(eDisabled, {1, 2, 3});
	CHECK(hits == 0);
	wld.add<Acceleration>(e1, {1, 2, 3});
	CHECK(hits == 1);
}

TEST_CASE("Query - group_by with sort_by plan and parallel execution") {
	TestWorld twld;
	const auto grpRel = wld.add();
	const auto gA = wld.add();
	const auto gB = wld.add();
	const auto tagA = wld.add();
	const auto tagB = wld.add();

	const auto a1 = wld.add();
	wld.add<Position>(a1, {30.0f, 0.0f, 0.0f});
	wld.add(a1, tagA);
	wld.add(a1, ecs::Pair(grpRel, gA));

	const auto a2 = wld.add();
	wld.add<Position>(a2, {10.0f, 0.0f, 0.0f});
	wld.add(a2, tagB);
	wld.add(a2, ecs::Pair(grpRel, gA));

	const auto a3 = wld.add();
	wld.add<Position>(a3, {20.0f, 0.0f, 0.0f});
	wld.add(a3, tagA);
	wld.add(a3, ecs::Pair(grpRel, gA));

	const auto b1 = wld.add();
	wld.add<Position>(b1, {5.0f, 0.0f, 0.0f});
	wld.add(b1, ecs::Pair(grpRel, gB));

	auto q = wld.query()
							 .all<Position>()
							 .group_by(grpRel)
							 .sort_by<Position>([](const ecs::World&, const void* lhs, const void* rhs) {
								 const auto& p0 = *static_cast<const Position*>(lhs);
								 const auto& p1 = *static_cast<const Position*>(rhs);
								 return p0.x < p1.x ? -1 : (p0.x > p1.x ? 1 : 0);
							 });

	auto qGroupA = q.group_id(gA);
	const auto iterPlan = qGroupA.test_iter_plan();
	CHECK(iterPlan.payloadKind == ecs::detail::QueryImpl::ExecPayloadKind::NonTrivial);
	CHECK((iterPlan.flags & ecs::detail::QueryImpl::QueryPlanFlag_Sorted) != 0);
	CHECK((iterPlan.flags & ecs::detail::QueryImpl::QueryPlanFlag_Grouped) != 0);

	std::atomic_uint32_t seenCount{0};
	std::atomic_uint32_t wrongGroup{0};
	qGroupA.each(
			[&](ecs::Iter& it) {
				if (it.group_id() != gA.id())
					wrongGroup.fetch_add(1, std::memory_order_relaxed);
				seenCount.fetch_add(it.size(), std::memory_order_relaxed);
			},
			ecs::QueryExecType::Parallel);
	CHECK(seenCount.load() == 3);
	CHECK(wrongGroup.load() == 0);
}

TEST_CASE("Query - OR with NOT returns empty when OR matches nothing") {
	TestWorld twld;
	const auto tagA = wld.add();
	const auto tagB = wld.add();
	const auto tagC = wld.add();

	const auto e1 = wld.add();
	wld.add<Position>(e1, {1, 0, 0});
	const auto e2 = wld.add();
	wld.add<Position>(e2, {2, 0, 0});
	wld.add(e2, tagC);

	auto qOrNot = wld.query().or_(tagA).or_(tagB).no(tagC);
	CHECK(qOrNot.count() == 0);

	auto qAllOrNot = wld.query().all<Position>().or_(tagA).or_(tagB).no(tagC);
	CHECK(qAllOrNot.count() == 0);
}

TEST_CASE("Query - each_walk updates version for changed queries") {
	TestWorld twld;
	const auto root = wld.add();
	const auto child = wld.add();
	wld.add<Position>(root, {1, 0, 0});
	wld.add<Position>(child, {2, 0, 0});
	wld.child(child, root);

	auto qChanged = wld.query().all<Position>().changed<Position>();
	uint32_t initialChanged = 0;
	qChanged.each([&](const Position&) {
		++initialChanged;
	});
	CHECK(initialChanged == 2);

	uint32_t beforeWalk = 0;
	qChanged.each([&](const Position&) {
		++beforeWalk;
	});
	CHECK(beforeWalk == 0);

	auto qWrite = wld.query().all<Position&>();
	qWrite.each_walk(
			[&](ecs::Iter& it) {
				auto pv = it.view_mut<Position>();
				GAIA_EACH(it) pv[i].x += 10.0f;
			},
			ecs::ChildOf);

	uint32_t afterWalk = 0;
	qChanged.each([&](const Position&) {
		++afterWalk;
	});
	CHECK(afterWalk == 2);
}

TEST_CASE("Query - each_arch respects group_id") {
	TestWorld twld;
	const auto grpRel = wld.add();
	const auto gA = wld.add();
	const auto gB = wld.add();

	const auto eA = wld.add();
	wld.add<Position>(eA, {1, 0, 0});
	wld.add(eA, ecs::Pair(grpRel, gA));

	const auto eB = wld.add();
	wld.add<Position>(eB, {2, 0, 0});
	wld.add(eB, ecs::Pair(grpRel, gB));

	auto q = wld.query().all<Position>().group_by(grpRel).group_id(gA);
	uint32_t archCount = 0;
	q.each_arch([&](ecs::Iter& it) {
		++archCount;
		CHECK(it.group_id() == gA.id());
	});
	CHECK(archCount == 1);
}

TEST_CASE("Query - direct Pair(Is, Base) mixed with semantic Is") {
	TestWorld twld;
	const auto baseA = wld.add();
	const auto midA = wld.add();
	const auto baseB = wld.add();
	const auto midB = wld.add();
	wld.add(midA, ecs::Pair(ecs::Is, baseA));
	wld.add(midB, ecs::Pair(ecs::Is, baseB));

	const auto eDirect = wld.add();
	wld.add(eDirect, ecs::Pair(ecs::Is, midA));
	wld.add(eDirect, ecs::Pair(ecs::Is, baseB));

	const auto eIndirect = wld.add();
	wld.add(eIndirect, ecs::Pair(ecs::Is, midA));
	wld.add(eIndirect, ecs::Pair(ecs::Is, midB));

	auto qDirectAndSemantic = wld.query()
																.all(ecs::Pair(ecs::Is, baseA))
																.all(ecs::Pair(ecs::Is, baseB), ecs::QueryTermOptions{}.direct());

	cnt::darray<ecs::Entity> matched;
	qDirectAndSemantic.each([&](ecs::Entity e) {
		matched.push_back(e);
	});
	CHECK(matched.size() == 1);
	CHECK(core::has(matched, eDirect));
	CHECK_FALSE(core::has(matched, eIndirect));
}

TEST_CASE("Query - frozen world cache sync") {
	SUBCASE("remove_chunk invalidates frozen query cache") {
		TestWorld twld;
		const auto e = wld.add();
		wld.add<Position>(e, {1, 2, 3});

		auto q = wld.query().all<Position>();
		CHECK(q.count() == 1);

		wld.del(e);
		wld.update();

		ecs::ExecScope scope(wld);
		CHECK(q.count() == 0);
	}

	SUBCASE("variable query cache syncs before freeze") {
		TestWorld twld;
		const auto likes = wld.add();
		const auto target = wld.add();
		const auto e1 = wld.add();
		wld.add<Position>(e1, {1, 0, 0});
		wld.add(e1, ecs::Pair(likes, target));

		auto q = wld.query().all<Position>().all(ecs::Pair(likes, ecs::Var0));
		q.set_var(ecs::Var0, target);
		CHECK(q.count() == 1);

		const auto e2 = wld.add();
		wld.add<Position>(e2, {2, 0, 0});
		wld.add<Acceleration>(e2, {0, 1, 0});
		wld.add(e2, ecs::Pair(likes, target));

		ecs::ExecScope scope(wld);
		CHECK(q.count() == 2);
	}

	SUBCASE("src entity version read while frozen") {
		TestWorld twld;
		const auto src = wld.add();
		wld.add<Position>(src, {1, 2, 3});
		const auto e = wld.add();
		wld.add<Acceleration>(e, {0, 1, 0});

		auto q = wld.query().all<Acceleration>().all<Position>(ecs::QueryTermOptions{}.src(src));
		CHECK(q.count() == 1);

		ecs::ExecScope scope(wld);
		CHECK(q.count() == 1);
	}
}

TEST_CASE("Query - access handles wildcard All and sort_by") {
	TestWorld twld;
	auto qReadPos = wld.query().all<Position>().no<Acceleration>();
	auto qWritePos = wld.query().all<Position&>().no<Acceleration>();
	auto qSortedByPos = wld.query().all<Acceleration>().sort_by<Position>(
			[](const ecs::World&, const void* lhs, const void* rhs) {
				const auto& p0 = *static_cast<const Position*>(lhs);
				const auto& p1 = *static_cast<const Position*>(rhs);
				return p0.x < p1.x ? -1 : (p0.x > p1.x ? 1 : 0);
			});

	CHECK(qReadPos.access(ecs::All) == ecs::QueryAccess::Read);
	CHECK(qWritePos.access(ecs::All) == ecs::QueryAccess::Write);
	CHECK(qSortedByPos.access(wld.get<Position>()) == ecs::QueryAccess::Read);
	CHECK(qSortedByPos.conflicts_with(qWritePos));
	CHECK(qWritePos.conflicts_with(qSortedByPos));
	CHECK_FALSE(qSortedByPos.conflicts_with(qReadPos));

	auto qWriteAll = wld.query().all<Scale>().writes(ecs::All);
	CHECK(qWriteAll.conflicts_with(qReadPos));
	CHECK(qReadPos.conflicts_with(qWriteAll));
}
namespace {
	struct MatchCountBaseComp {
		GAIA_INHERITABLE();
		int v = 0;
	};
	struct MatchCountDerivedComp {
		int v = 0;
		int extra = 0;
	};
} // namespace

TEST_CASE("Query - archetype match count covers direct, pair wildcard, and base ids") {
	TestWorld twld;
	const auto baseId = wld.add<MatchCountBaseComp>().entity;
	const auto derivedId = wld.add<MatchCountDerivedComp>().entity;
	wld.as(derivedId, baseId);
	const auto absentId = wld.add();
	const auto relA = wld.add();
	const auto relB = wld.add();
	const auto tgt1 = wld.add();
	const auto tgt2 = wld.add();

	const auto e = wld.add();
	wld.build(e)
			.add<MatchCountDerivedComp>()
			.add(ecs::Pair(relA, tgt1))
			.add(ecs::Pair(relA, tgt2))
			.add(ecs::Pair(relB, tgt1));

	const auto* pArchetype = wld.fetch(e).pArchetype;
	CHECK(pArchetype != nullptr);
	if (pArchetype == nullptr)
		return;

	CHECK(ecs::world_component_index_match_count(wld, *pArchetype, derivedId) == 1U);
	CHECK(ecs::world_component_index_match_count(wld, *pArchetype, baseId) == 1U);
	CHECK(ecs::world_component_index_match_count(wld, *pArchetype, absentId) == 0U);
	CHECK(ecs::world_component_index_match_count(wld, *pArchetype, ecs::All) == 0U);
	CHECK(ecs::world_component_index_match_count(wld, *pArchetype, ecs::Pair(relA, tgt1)) == 1U);
	CHECK(ecs::world_component_index_match_count(wld, *pArchetype, ecs::Pair(relB, tgt2)) == 0U);
	CHECK(ecs::world_component_index_match_count(wld, *pArchetype, ecs::Pair(relA, ecs::All)) == 2U);
	CHECK(ecs::world_component_index_match_count(wld, *pArchetype, ecs::Pair(ecs::All, tgt1)) == 2U);
	CHECK(ecs::world_component_index_match_count(wld, *pArchetype, ecs::Pair(ecs::All, ecs::All)) == 3U);

	auto qBase = wld.query().all<MatchCountBaseComp>().all(ecs::Pair(relA, ecs::All)).no(absentId);
	CHECK(qBase.count() == 1U);
}
namespace {
	struct SparseSrcTag {
		GAIA_STORAGE(Sparse);
		int value = 0;
	};
} // namespace

TEST_CASE("Query - sparse chunk write updates tracked src entity and Is-ancestor versions") {
	TestWorld twld;
	(void)wld.add<SparseSrcTag>();

	const auto base = wld.add();
	const auto derived = wld.add();
	wld.as(derived, base);
	wld.add<Position>(base, {1, 2, 3});
	wld.add<SparseSrcTag>(base, {10});

	const auto directSrc = wld.add();
	wld.add<Position>(directSrc, {4, 5, 6});
	wld.add<SparseSrcTag>(directSrc, {20});

	// Add extra unrelated entities in the same chunk so m_srcEntityVersions.size() < chunk row count.
	GAIA_FOR(16) {
		const auto filler = wld.add();
		wld.add<Position>(filler, {(float)i, 0.0f, 0.0f});
		wld.add<SparseSrcTag>(filler, {(int)i});
	}

	const auto watcher = wld.add();
	wld.add<Acceleration>(watcher, {1, 1, 1});

	auto qDirect = wld.query().all<Acceleration>().all<SparseSrcTag>(ecs::QueryTermOptions{}.src(directSrc));
	auto qDerived = wld.query().all<Acceleration>().all<SparseSrcTag>(ecs::QueryTermOptions{}.src(derived).trav(ecs::Is));
	CHECK(qDirect.count() == 1U);
	CHECK(qDerived.count() == 1U);

	const auto verDirectBefore = ecs::world_entity_archetype_version(wld, directSrc);
	const auto verDerivedBefore = ecs::world_entity_archetype_version(wld, derived);

	auto qWrite = wld.query().all<Position>().all<SparseSrcTag&>();
	qWrite.each([](const Position&, SparseSrcTag& s) {
		s.value += 1;
	});

	CHECK(ecs::world_entity_archetype_version(wld, directSrc) != verDirectBefore);
	CHECK(ecs::world_entity_archetype_version(wld, derived) != verDerivedBefore);

	// Also verify relation caches on relationless entities return empty and reflect later edges.
	const auto rel = wld.add();
	const auto lone = wld.add();
	const auto peer = wld.add();
	uint32_t cnt = 0;
	wld.targets_trav(rel, lone, [&](ecs::Entity) {
		++cnt;
	});
	wld.targets(lone, ecs::All, [&](ecs::Entity) {
		++cnt;
	});
	wld.sources(ecs::All, lone, [&](ecs::Entity) {
		++cnt;
	});
	CHECK(cnt == 0U);
	wld.add(lone, ecs::Pair(rel, peer));
	wld.targets_trav(rel, lone, [&](ecs::Entity tgt) {
		CHECK(tgt == peer);
		++cnt;
	});
	CHECK(cnt == 1U);
}

TEST_CASE("Query - match scratch preserves stamp pages across acquire when released with keepStamps") {
	TestWorld twld;
	{
		auto& s1 = ecs::query_match_scratch_acquire(wld);
		const auto v1 = s1.next_match_version();
		CHECK(v1 > 0U);
		ecs::query_match_scratch_release(wld, true);

		auto& s2 = ecs::query_match_scratch_acquire(wld);
		CHECK(s2.matchVersion == v1);
		const auto v2 = s2.next_match_version();
		CHECK(v2 == v1 + 1U);
		ecs::query_match_scratch_release(wld, false);

		auto& s3 = ecs::query_match_scratch_acquire(wld);
		CHECK(s3.matchVersion == 0U);
		ecs::query_match_scratch_release(wld, false);
	}
}

TEST_CASE("Query - direct entity seed count handles bucketed and streamed paths") {
	TestWorld twld;
	const auto relA = wld.add();
	const auto relB = wld.add();
	wld.add(relA, ecs::DontFragment);
	wld.add(relA, ecs::Exclusive);
	wld.add(relB, ecs::DontFragment);
	wld.add(relB, ecs::Exclusive);
	const auto tgt = wld.add();

	// Spread seeded entities across 32 distinct archetypes so bucket counting indexes multiple archetype ids.
	GAIA_FOR(32U) {
		const auto uniqueTag = wld.add();
		GAIA_FOR_(3U, j) {
			const auto e = wld.add();
			wld.add<Position>(e, {(float)i, (float)j, 0.0f});
			wld.add(e, uniqueTag);
			if ((i & 1U) == 0U)
				wld.add<Acceleration>(e, {1, 0, 0});
			wld.add(e, ecs::Pair(relA, tgt));
			if (j == 0U)
				wld.add(e, ecs::Pair(relB, tgt));
			if (j == 2U)
				wld.enable(e, false);
		}
	}

	// Bucketed ALL-seed path (non-fragmenting seed + structural ALL/NOT).
	auto qBucket = wld.query().all(ecs::Pair(relA, tgt)).all<Position>().no<Acceleration>();
	CHECK(qBucket.count() == 32U);
	CHECK(qBucket.count(ecs::Constraints::DisabledOnly) == 16U);
	CHECK(qBucket.count(ecs::Constraints::AcceptAll) == 48U);

	// Non-bucketed streamed path (two non-fragmenting terms).
	auto qStreamed = wld.query().all(ecs::Pair(relA, tgt)).all(ecs::Pair(relB, tgt));
	CHECK(qStreamed.count() == 32U);
}

TEST_CASE("QueryCache - archetype removal maintains bidirectional tracking across multiple queries") {
	TestWorld twld;
	wld.set_default_max_lifespan(1);

	const auto exclA = wld.add();
	const auto exclB = wld.add();
	auto qA = wld.query().all<Position>().no(exclA);
	auto qB = wld.query().all<Position>().no(exclB);

	cnt::darray<ecs::Entity> tempEnts;
	GAIA_FOR(32U) {
		const auto tag = wld.add();
		const auto e = wld.add();
		wld.build(e).add<Position>().add(tag);
		tempEnts.push_back(e);
	}
	const auto survivor = wld.add();
	wld.add<Position>(survivor, {1, 2, 3});

	CHECK(qA.count() == 33U);
	CHECK(qB.count() == 33U);
	CHECK(wld.verify_query_cache());

	for (const auto e: tempEnts)
		wld.del(e);
	GAIA_FOR(20U) wld.update();

	CHECK(wld.verify_query_cache());
	CHECK(qA.count() == 1U);
	CHECK(qB.count() == 1U);
}

TEST_CASE("Query - indexed match_filters works across batch runners, count, empty, and grouped/sorted views") {
	TestWorld twld;
	const auto e1 = wld.add();
	const auto e2 = wld.add();
	wld.add<Position>(e1, {1, 0, 0});
	wld.add<Acceleration>(e1, {0, 0, 0});
	wld.add<Scale>(e1, {1, 1, 1});
	wld.add<Position>(e2, {2, 0, 0});
	wld.add<Acceleration>(e2, {0, 0, 0});
	wld.add<Scale>(e2, {2, 2, 2});

	auto qIter = wld.query().all<Position>().all<Acceleration>().all<Scale>().changed<Scale>();
	auto qSorted = wld.query()
										 .all<Position>()
										 .all<Scale>()
										 .changed<Scale>()
										 .sort_by<Position>([](const ecs::World&, const void* a, const void* b) {
											 const auto& pa = *static_cast<const Position*>(a);
											 const auto& pb = *static_cast<const Position*>(b);
											 return pa.x < pb.x ? -1 : (pa.x > pb.x ? 1 : 0);
										 });

	CHECK_FALSE(qIter.empty());
	CHECK(qIter.count() == 2U);
	uint32_t seen = 0;
	qIter.each([&](ecs::Iter& it) {
		seen += it.size();
	});
	CHECK(seen == 2U);
	CHECK(qIter.empty());
	CHECK(qIter.count() == 0U);

	seen = 0;
	qSorted.each([&](ecs::Iter& it) {
		seen += it.size();
	});
	CHECK(seen == 2U);
	seen = 0;
	qSorted.each([&](ecs::Iter& it) {
		seen += it.size();
	});
	CHECK(seen == 0U);

	wld.set<Scale>(e1) = {3, 3, 3};
	CHECK_FALSE(qIter.empty());
	CHECK(qIter.count() == 2U);
	seen = 0;
	qSorted.each([&](ecs::Iter& it) {
		seen += it.size();
	});
	CHECK(seen == 2U);
}

TEST_CASE("Query - arr appends cleanly across plain, filtered, and direct-seed queries and each_walk orders deterministically") {
	TestWorld twld;

	const auto rel = wld.add();
	wld.add(rel, ecs::DontFragment);
	wld.add(rel, ecs::Exclusive);
	const auto tgt = wld.add();

	const auto root = wld.add();
	const auto childA = wld.add();
	const auto childB = wld.add();
	const auto grandChild = wld.add();
	wld.add<Position>(root, {1.0f, 0.0f, 0.0f});
	wld.add<Position>(childA, {2.0f, 0.0f, 0.0f});
	wld.add<Position>(childB, {3.0f, 0.0f, 0.0f});
	wld.add<Position>(grandChild, {4.0f, 0.0f, 0.0f});
	wld.child(childA, root);
	wld.child(childB, root);
	wld.child(grandChild, childA);
	wld.add(childA, ecs::Pair(rel, tgt));
	wld.add(grandChild, ecs::Pair(rel, tgt));

	// Appending to a non-empty container preserves existing elements and reserves size() + addCnt.
	cnt::darray<ecs::Entity> out;
	out.push_back(ecs::EntityBad);
	auto qPlain = wld.query().all<Position>();
	qPlain.arr(out);
	CHECK(out.size() == 5U);
	CHECK(out[0] == ecs::EntityBad);

	// Direct-seed non-fragmenting query via arr().
	cnt::darray<ecs::Entity> seeded;
	auto qSeeded = wld.query().all<Position>().all(ecs::Pair(rel, tgt));
	qSeeded.arr(seeded);
	CHECK(seeded.size() == 2U);
	CHECK(core::has(seeded, childA));
	CHECK(core::has(seeded, grandChild));

	// Filtered arr() consumes changed version even on empty second call.
	auto qChanged = wld.query().all<Position>().changed<Position>();
	cnt::darray<ecs::Entity> changedOut;
	qChanged.arr(changedOut);
	CHECK(changedOut.size() == 4U);
	changedOut.clear();
	qChanged.arr(changedOut);
	CHECK(changedOut.empty());

	// Single-pass CSR ordered_entities_walk produces exact Down and Up traversal order.
	cnt::darray<ecs::Entity> downOrder;
	qPlain.each_walk(
			[&](ecs::Entity e) {
				downOrder.push_back(e);
			},
			ecs::ChildOf, ecs::TravOrder::Down);
	CHECK(downOrder.size() == 4U);
	CHECK(downOrder[0] == root);
	CHECK(downOrder[1] == childA);
	CHECK(downOrder[2] == grandChild);
	CHECK(downOrder[3] == childB);

	cnt::darray<ecs::Entity> upOrder;
	qPlain.each_walk(
			[&](ecs::Entity e) {
				upOrder.push_back(e);
			},
			ecs::ChildOf, ecs::TravOrder::Up);
	CHECK(upOrder.size() == 4U);
	CHECK(upOrder[0] == grandChild);
	CHECK(upOrder[1] == childA);
	CHECK(upOrder[2] == childB);
	CHECK(upOrder[3] == root);
}

TEST_CASE("Query - unfiltered empty and count avoid eager component index rebuilds while filtered paths still match") {
	TestWorld twld;

	const auto e0 = wld.add();
	wld.add<Position>(e0, {1.0f, 2.0f, 3.0f});
	wld.add<Scale>(e0, {1.0f, 1.0f, 1.0f});

	auto qUnfiltered = wld.query().all<Position>().all<Scale>();
	auto qFiltered = wld.query().all<Position>().all<Scale>().changed<Scale>();

	CHECK_FALSE(qUnfiltered.empty());
	CHECK(qUnfiltered.count() == 1U);
	CHECK_FALSE(qFiltered.empty());
	CHECK(qFiltered.count() == 1U);

	// Consume changed state on filtered query.
	cnt::darray<ecs::Entity> out;
	qFiltered.arr(out);
	CHECK(out.size() == 1U);
	CHECK(qFiltered.empty());
	CHECK(qFiltered.count() == 0U);

	// Add a new archetype directly via EntityBuilder so e0's chunk is untouched.
	const auto tag = wld.add();
	const auto e1 = wld.add();
	wld.build(e1).add<Position>().add<Scale>().add(tag);
	wld.set<Scale>(e1) = {2.0f, 2.0f, 2.0f};

	CHECK_FALSE(qUnfiltered.empty());
	CHECK(qUnfiltered.count() == 2U);
	CHECK_FALSE(qFiltered.empty());
	CHECK(qFiltered.count() == 1U);
}

TEST_CASE("Query - register_archetype fast path advances lastArchetypeId without redundant VM passes") {
	TestWorld twld;

	const auto excl = wld.add();
	const auto e0 = wld.add();
	wld.add<Position>(e0, {1.0f, 2.0f, 3.0f});
	wld.add<Acceleration>(e0, {1.0f, 0.0f, 0.0f});

	auto q = wld.query().all<Position>().all<Acceleration>().any<Scale>().no(excl);
	CHECK_FALSE(q.empty());
	CHECK(q.count() == 1U);
#if GAIA_ECS_TEST_HOOKS
	const auto initialPasses = q.fetch().test_match_pass_count();
	CHECK(initialPasses == 1U);
#endif

	// Create matching and excluded new archetypes that hit register_archetype direct fast path.
	GAIA_FOR(8U) {
		const auto tag = wld.add();
		const auto eMatch = wld.add();
		wld.build(eMatch).add<Position>().add<Acceleration>().add(tag);
		CHECK_FALSE(q.empty());
		CHECK(q.count() == 2U + i);

		const auto eExcl = wld.add();
		wld.build(eExcl).add<Position>().add<Acceleration>().add(excl).add(tag);
		CHECK_FALSE(q.empty());
		CHECK(q.count() == 2U + i);
	}

#if GAIA_ECS_TEST_HOOKS
	CHECK(q.fetch().test_match_pass_count() == initialPasses);
#endif

	// An unrelated archetype without create selectors does not call register_archetype, and incremental VM matching still works.
	const auto unrelatedTag = wld.add();
	const auto eUnrelated = wld.add();
	wld.build(eUnrelated).add<Scale>().add(unrelatedTag);
	CHECK(q.count() == 9U);
	CHECK(wld.verify_query_cache());
}

#if !GAIA_ASSERT_ENABLED
namespace {
	uint32_t g_tooManyTermsErrors = 0;

	void count_error_log(util::LogLevel level, const char*, va_list) {
		if (level == util::LogLevel::Error)
			++g_tooManyTermsErrors;
	}
} // namespace

TEST_CASE("Query - more than MAX_ITEMS_IN_QUERY terms is rejected as invalid") {
	// With asserts disabled (Release, or Debug with GAIA_DISABLE_ASSERTS) a query with more than
	// MAX_ITEMS_IN_QUERY terms fails closed: it is invalid and matches nothing, it never runs partially.
	TestWorld twld;

	constexpr uint32_t Terms = ecs::MAX_ITEMS_IN_QUERY + 1;
	ecs::Entity terms[Terms]{};
	GAIA_FOR(Terms) terms[i] = wld.add();

	// Has the first MAX_ITEMS_IN_QUERY terms only.
	const auto first = wld.add();
	GAIA_FOR(ecs::MAX_ITEMS_IN_QUERY) wld.add(first, terms[i]);
	// Has all terms.
	const auto second = wld.add();
	GAIA_FOR(Terms) wld.add(second, terms[i]);

	g_tooManyTermsErrors = 0;
	util::set_log_func(count_error_log);
	auto query = wld.uquery();
	GAIA_FOR(Terms) query.all(terms[i]);
	// Query commands are executed lazily: compile them while the error counter is installed.
	const bool queryValid = query.valid();
	util::set_log_func(util::detail::log_cached);

	CHECK(g_tooManyTermsErrors >= 1);
	CHECK(!queryValid);
	CHECK(query.count() == 0);
	CHECK(query.empty());

	uint32_t visited = 0;
	query.each([&]() {
		++visited;
	});
	CHECK(visited == 0);

	cnt::darr<ecs::Entity> entities;
	query.arr(entities);
	CHECK(entities.empty());

	// The same first 12 terms without the rejected one stay valid and are not affected by the invalid query's cache entry.
	auto query12 = wld.uquery();
	GAIA_FOR(ecs::MAX_ITEMS_IN_QUERY) query12.all(terms[i]);
	CHECK(query12.valid());
	CHECK(query12.count() == 2);
}

TEST_CASE("Query Filter - more than MAX_ITEMS_IN_QUERY changed filters is rejected as invalid") {
	TestWorld twld;

	const auto term = wld.add();
	const auto entity = wld.add();
	wld.add(entity, term);

	g_tooManyTermsErrors = 0;
	util::set_log_func(count_error_log);
	auto query = wld.uquery().all(term);
	GAIA_FOR(ecs::MAX_ITEMS_IN_QUERY + 1) query.changed(term);
	// Query commands are executed lazily: compile them while the error counter is installed.
	const bool queryValid = query.valid();
	util::set_log_func(util::detail::log_cached);

	CHECK(g_tooManyTermsErrors >= 1);
	CHECK(!queryValid);
	CHECK(query.count() == 0);
}
#endif
