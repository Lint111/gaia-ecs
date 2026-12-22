#include "test_common.h"
#include <chrono>
#include <condition_variable>
#include <limits>
#include <mutex>
#include <thread>
#include "test_mt_shared.h"

TEST_CASE("ECS - Query::each parallel cmd_buffer_st and QueryExecDesc threshold") {
	ecs::World world;
	(void)world.add<Acceleration>();
	constexpr uint32_t Count = 500;
	GAIA_FOR(Count) {
		auto e = world.add();
		world.add<Position>(e, {float(i), 0.0f, 0.0f});
	}

	// Custom counting scheduler to verify minEntitiesForParallel serial fallback.
	struct CountSched {
		std::atomic_uint32_t parCalls{0};
		uint32_t lastGroupSize = 0;

		ecs::Sched sched() {
			ecs::Sched s = ecs::sched_def();
			s.pCtx = this;
			s.sched_par = [](void* pCtx, const ecs::SchedParDesc* pDesc) -> ecs::SchedToken {
				auto& self = *static_cast<CountSched*>(pCtx);
				self.parCalls.fetch_add(1, std::memory_order_relaxed);
				self.lastGroupSize = pDesc->groupSize;
				return ecs::sched_def().sched_par(ecs::sched_def().pCtx, pDesc);
			};
			return s;
		}
	} counter;
	world.set_sched(counter.sched());

	auto q = world.query().all<Position&>();

	// Below threshold -> executes serially with zero scheduler calls.
	ecs::QueryExecDesc belowDesc{};
	belowDesc.execType = ecs::QueryExecType::Parallel;
	belowDesc.minEntitiesForParallel = Count + 1U;
	q.each(
			[](ecs::Iter& it) {
				auto pos = it.view_mut<Position>(0);
				GAIA_FOR_(it.size(), i) pos[i].x += 1.0f;
			},
			belowDesc);
	CHECK(counter.parCalls.load(std::memory_order_relaxed) == 0U);

	// Above threshold -> dispatches in parallel with custom groupSize and safe per-worker cmd_buffer_st().
	ecs::QueryExecDesc aboveDesc{};
	aboveDesc.execType = ecs::QueryExecType::Parallel;
	aboveDesc.groupSize = 2;
	aboveDesc.minEntitiesForParallel = 100;
	q.each(
			[](ecs::Iter& it) {
				auto pos = it.view_mut<Position>(0);
				auto ents = it.view<ecs::Entity>();
				auto& cmd = it.cmd_buffer_st();
				GAIA_FOR_(it.size(), i) {
					pos[i].x += 1.0f;
					cmd.add<Acceleration>(ents[i], {pos[i].x, 0.0f, 0.0f});
				}
			},
			aboveDesc);
	CHECK(counter.parCalls.load(std::memory_order_relaxed) == 1U);
	CHECK(counter.lastGroupSize == 2U);

	uint32_t accMatches = 0;
	world.query().all<const Position>().all<const Acceleration>().each([&](const Position& p, const Acceleration& v) {
		CHECK(v.x == doctest::Approx(p.x));
		++accMatches;
	});
	CHECK(accMatches == Count);
}

TEST_CASE("ECS - Frozen World supports concurrent retained queries, uquery, relations, groups, and nested parallel") {
	auto& tp = mt::ThreadPool::get();
	const auto hw = core::get_max(4U, tp.hw_thread_cnt());
	tp.set_max_workers(hw, hw);

	ecs::World world;
	const auto rel = world.add();
	const auto root = world.add();
	const auto basePrefab = world.add();
	world.add<Position>(basePrefab, {7.0f, 0.0f, 0.0f});

	const auto grpA = world.add();
	const auto grpB = world.add();

	constexpr uint32_t Count = 600;
	cnt::darray<ecs::Entity> entities;
	entities.reserve(Count);
	GAIA_FOR(Count) {
		auto e = world.add();
		world.add<Position>(e, {float(i), 0.0f, 0.0f});
		world.add<Rotation>(e, {1.0f, 0.0f, 0.0f, 0.0f});
		world.add<Acceleration>(e, {2.0f, 0.0f, 0.0f});
		world.add(e, ecs::Pair(rel, (i == 0) ? root : entities[i - 1]));
		world.add(e, ecs::Pair(ecs::ChildOf, (i & 1) == 0 ? grpA : grpB));
		world.as(e, basePrefab);
		entities.push_back(e);
	}

	// Pre-created retained queries (compiled before ExecScope; syncQueries warms them).
	auto qPosWrite = world.query().all<Position&>();
	auto qRotWrite = world.query().all<Rotation&>();
	auto qSharedRead1 = world.query().all<const Acceleration>();
	auto qSharedRead2 = world.query().all<const Acceleration>();
	auto qGrouped1 = world.query().all<const Position>().group_by(ecs::ChildOf);
	auto qGrouped2 = world.query().all<const Position>().group_by(ecs::ChildOf);
	// Compile cached queries once on coordinator before freezing.
	(void)qPosWrite.fetch();
	(void)qRotWrite.fetch();
	(void)qSharedRead1.fetch();
	(void)qSharedRead2.fetch();
	(void)qGrouped1.fetch();
	(void)qGrouped2.fetch();

	std::atomic_uint32_t sharedReadSum{0};
	std::atomic_uint32_t uquerySum{0};
	std::atomic_uint32_t relationHits{0};
	std::atomic_uint32_t groupHitsA{0};
	std::atomic_uint32_t groupHitsB{0};

	{
		ecs::ExecScopeDesc scopeDesc{};
		scopeDesc.syncQueries = true;
		ecs::ExecScope scope(world, scopeDesc);
		CHECK(world.frozen());

		// Launch 6 concurrent systems on the same frozen World (removing CityZens's 1-World-system wall!).
		mt::Job jobs[6];
		jobs[0].func = [&]() {
			// Disjoint write + nested parallel inside an ExecScope!
			qPosWrite.each(
					[](ecs::Iter& it) {
						auto pos = it.view_mut<Position>(0);
						GAIA_FOR_(it.size(), i) pos[i].x += 10.0f;
					},
					ecs::QueryExecType::Parallel);
		};
		jobs[1].func = [&]() {
			// Disjoint write on Rotation via serial retained query on a worker thread.
			ecs::WorkerBind bind(scope.pool().worker(tp.worker_idx()), uint64_t(scope.next_work_order()) << 32);
			qRotWrite.each([](Rotation& r) {
				r.x += 5.0f;
			});
		};
		jobs[2].func = [&]() {
			// Concurrent shared-QueryInfo read + grouped query on grpA.
			qSharedRead1.each([&](const Acceleration& a) {
				sharedReadSum.fetch_add((uint32_t)a.x, std::memory_order_relaxed);
			});
			qGrouped1.group_id(grpA).each([&](const Position&) {
				groupHitsA.fetch_add(1, std::memory_order_relaxed);
			});
		};
		jobs[3].func = [&]() {
			// Concurrent shared-QueryInfo read + grouped query on grpB (same QueryInfo, different group!).
			qSharedRead2.each([&](const Acceleration& a) {
				sharedReadSum.fetch_add((uint32_t)a.x, std::memory_order_relaxed);
			});
			qGrouped2.group_id(grpB).each([&](const Position&) {
				groupHitsB.fetch_add(1, std::memory_order_relaxed);
			});
		};
		jobs[4].func = [&]() {
			// Concurrent uncached uquery() construction and execution on frozen World!
			GAIA_FOR(4) {
				world.uquery().all<const Acceleration>().each([&](const Acceleration& a) {
					uquerySum.fetch_add((uint32_t)a.x, std::memory_order_relaxed);
				});
			}
		};
		jobs[5].func = [&]() {
			// Concurrent cold relation traversal queries (targets_all, sources_all, as_targets, is, target).
			GAIA_FOR(50) {
				const auto e = entities[i];
				if (world.is(e, basePrefab))
					relationHits.fetch_add(1, std::memory_order_relaxed);
				if (world.target(e, rel) != ecs::EntityBad)
					relationHits.fetch_add(1, std::memory_order_relaxed);
				if (world.target(e, ecs::All) != ecs::EntityBad)
					relationHits.fetch_add(1, std::memory_order_relaxed);
				world.sources(ecs::All, e, [&](ecs::Entity) {
					relationHits.fetch_add(1, std::memory_order_relaxed);
				});
			}
		};

		mt::JobHandle handles[6];
		GAIA_FOR(6) {
			jobs[i].flags = mt::JobCreationFlags::ManualDelete;
			handles[i] = tp.add(GAIA_MOV(jobs[i]));
		}
		tp.submit(std::span(handles, 6));
		GAIA_FOR(6) {
			tp.wait(handles[i]);
			tp.del(handles[i]);
		}

		CHECK(scope.commit());
	}

	CHECK(sharedReadSum.load(std::memory_order_relaxed) == Count * 4U);
	CHECK(uquerySum.load(std::memory_order_relaxed) == Count * 8U);
	CHECK(groupHitsA.load(std::memory_order_relaxed) == Count / 2U);
	CHECK(groupHitsB.load(std::memory_order_relaxed) == Count / 2U);
	CHECK(relationHits.load(std::memory_order_relaxed) >= 150U);
	CHECK(world.get<Position>(entities[0]).x == doctest::Approx(10.0f));
	CHECK(world.get<Position>(entities[Count - 1]).x == doctest::Approx(float(Count - 1) + 10.0f));
	CHECK(world.get<Rotation>(entities[0]).x == doctest::Approx(6.0f));
}
namespace {
	struct Phase4SchedBase {
		GAIA_INHERITABLE();
		int hp = 0;
	};
	struct Phase4SchedDerived {
		int hp = 0;
		int armor = 0;
	};
} // namespace

TEST_CASE("ECS - Component inheritance conflict aliasing and inherited prefab QueryWork") {
	using SchedBase = Phase4SchedBase;
	using SchedDerived = Phase4SchedDerived;

	TestWorld twld;
	const auto baseId = wld.add<SchedBase>().entity;
	const auto derivedId = wld.add<SchedDerived>().entity;
	wld.as(derivedId, baseId);

	auto qWriteDerived = wld.query().all<SchedDerived&>();
	auto qReadBase = wld.query().all<const SchedBase>();
	auto qWriteBase = wld.query().all<SchedBase&>();
	auto qReadDerived = wld.query().all<const SchedDerived>();
	auto qIndependent = wld.query().all<const Position>();

	// Both directions must detect aliasing between derived and inheritable base components.
	CHECK(qWriteDerived.conflicts_with(qReadBase));
	CHECK(qReadBase.conflicts_with(qWriteDerived));
	CHECK(qWriteBase.conflicts_with(qReadDerived));
	CHECK(qReadDerived.conflicts_with(qWriteBase));
	CHECK_FALSE(qReadBase.conflicts_with(qReadDerived));
	CHECK_FALSE(qWriteDerived.conflicts_with(qIndependent));

	// Verify systems_run() wires sched.dep between Derived writer and Base reader.
	ExternalSchedProbe probe;
	wld.set_sched(probe.sched());

	const auto e = wld.add();
	wld.add<SchedDerived>(e, {10, 5});
	int observedHp = 0;
	wld.system()
			.all<SchedDerived&>()
			.mode(ecs::QueryExecType::Parallel)
			.on_each([](SchedDerived& d) {
				d.hp += 7;
			});
	wld.system()
			.all<const SchedBase>()
			.mode(ecs::QueryExecType::Parallel)
			.on_each([&](const SchedBase& b) {
				observedHp += b.hp;
			});

	wld.update();
	CHECK(probe.addParallelCalls == 2);
	CHECK(probe.depCalls == 1);
	CHECK(probe.depFirst[0].value[0] == 1);
	CHECK(probe.depSecond[0].value[0] == 2);
	CHECK(observedHp == 17);
	wld.reset_sched();

	// Verify QueryWork::prepare_typed() and Query::job() resolve inherited base via non-inheriting intermediate prefab.
	wld.add(baseId, ecs::Pair(ecs::OnInstantiate, ecs::Inherit));
	wld.add(derivedId, ecs::Pair(ecs::OnInstantiate, ecs::Inherit));
	const auto rootPrefab = wld.prefab();
	wld.add<SchedDerived>(rootPrefab, {42, 9});
	const auto midPrefab = wld.prefab();
	wld.as(midPrefab, rootPrefab);
	const auto instance = wld.add();
	wld.as(instance, midPrefab);
	wld.add<Position>(instance, {1.0f, 2.0f, 3.0f});

	auto qInst = wld.query().all<const Position>().all<const SchedBase>();
	int serialSum = 0;
	qInst.each([&](const Position&, const SchedBase& b) {
		serialSum += b.hp;
	});
	CHECK(serialSum == 42);

	int workSum = 0;
	ecs::ExecPool pool(wld, 2);
	{
		ecs::ExecScope scope(wld, {&pool, false});
		ecs::QueryWork work;
		auto func = [&](const Position&, const SchedBase& b) {
			workSum += b.hp;
		};
		CHECK(work.prepare_typed<decltype(func)>(qInst) == ecs::QueryJobStatus::Ready);
		work.run_range({0, work.batch_cnt()}, pool.worker(0), func);
		CHECK(scope.commit());
	}
	CHECK(workSum == serialSum);
}

TEST_CASE("ECS - systems_run pipelines payload deps and flushes on structural and changed visibility") {
	SUBCASE("structural(true) flushes before conflicting successor") {
		TestWorld twld;
		ExternalSchedProbe probe;
		wld.set_sched(probe.sched());

		constexpr uint32_t Count = 8;
		GAIA_FOR(Count) {
			auto e = wld.add();
			wld.add<Position>(e, {float(i), 0.0f, 0.0f});
		}

		uint32_t seenAfterDelete = 0;
		wld.system()
				.all<Position&>()
				.structural(true)
				.mode(ecs::QueryExecType::Parallel)
				.on_each([](ecs::Iter& it) {
					auto entities = it.view<ecs::Entity>();
					auto pos = it.view_mut<Position>();
					auto& cmds = it.cmd_buffer_st();
					GAIA_EACH(it) {
						if (pos[i].x < 4.0f)
							cmds.del(entities[i]);
					}
				});
		wld.system()
				.all<const Position>()
				.mode(ecs::QueryExecType::Parallel)
				.on_each([&](ecs::Iter& it) {
					seenAfterDelete += it.size();
				});

		wld.update();
		CHECK(probe.addParallelCalls == 2);
		CHECK(probe.depCalls == 0);
		CHECK(probe.waitsBeforeParallelAdd[1] == 1);
		CHECK(seenAfterDelete == 4);
	}

	SUBCASE("changed<T>() flushes before preparing successor") {
		TestWorld twld;
		ExternalSchedProbe probe;
		wld.set_sched(probe.sched());

		constexpr uint32_t Count = 6;
		GAIA_FOR(Count) {
			auto e = wld.add();
			wld.add<Position>(e, {float(i), 0.0f, 0.0f});
		}

		uint32_t changedHits = 0;
		auto writer = wld.system()
											.all<Position&>()
											.mode(ecs::QueryExecType::Parallel)
											.on_each([](Position& p) {
												p.x += 1.0f;
											});
		auto reader = wld.system()
											.all<const Position>()
											.changed<Position>()
											.mode(ecs::QueryExecType::Parallel)
											.on_each([&](const Position&) {
												++changedHits;
											});
		(void)writer;
		(void)reader;

		// First update: writer writes Position, visibility flush commits versions, reader sees all 6 changed entities.
		wld.update();
		CHECK(probe.addParallelCalls == 2);
		CHECK(probe.depCalls == 0);
		CHECK(probe.waitsBeforeParallelAdd[1] == 1);
		CHECK(changedHits == Count);
	}
}

TEST_CASE("ECS - Compiled ExecGraph supports Queries, Systems, Custom Tasks in Push and Pull modes") {
	struct GraphTag {};
	TestWorld twld;
	(void)wld.add<GraphTag>();

	constexpr uint32_t Count = 512;
	cnt::darray<ecs::Entity> entities;
	entities.reserve(Count);
	GAIA_FOR(Count) {
		auto e = wld.add();
		wld.add<Position>(e, {1.0f, 0.0f, 0.0f});
		wld.add<Acceleration>(e, {2.0f, 0.0f, 0.0f});
		entities.push_back(e);
	}

	const auto customRes = wld.add();
	auto qAddAcc = wld.query().all<Position&>().all<const Acceleration>();
	auto qTagCheck = wld.query().all<const GraphTag>();

	std::atomic_uint32_t systemVisits{0};
	const auto sysDoublePos = wld.system()
																.all<Position&>()
																.mode(ecs::QueryExecType::Parallel)
																.on_each([&](Position& p) {
																	p.x *= 2.0f;
																	systemVisits.fetch_add(1, std::memory_order_relaxed);
																})
																.entity();

	struct TaskState {
		std::atomic_uint32_t parSum{0};
		uint32_t mainThreadRuns = 0;
		uint32_t tagHits = 0;
		std::thread::id coordinatorTid{};
		cnt::darray<ecs::Entity>* pEntities = nullptr;
	} state{};
	state.coordinatorTid = std::this_thread::get_id();
	state.pEntities = &entities;

	ecs::ExecGraph graph(wld);

	// 1. Query node: Position.x += Acceleration.x (1 -> 3 on first run)
	const auto hQuery = graph.add_query(
			qAddAcc,
			[](Position& p, const Acceleration& a) {
				p.x += a.x;
			},
			ecs::QueryExecType::Parallel);
	// 2. System node: Position.x *= 2 (conflicts payload-only with hQuery -> intra-phase DAG edge!)
	const auto hSys = graph.add_system(sysDoublePos);

	// 3. ParallelFor custom task: writes customRes & emits structural add<GraphTag> on first 8 entities.
	const ecs::Entity tagEntity = wld.add<GraphTag>().entity;
	const ecs::Entity taskWrites[2] = {customRes, tagEntity};
	ecs::ExecTaskDesc parTask{};
	parTask.pCtx = &state;
	parTask.mode = ecs::ExecTaskMode::ParallelFor;
	parTask.execType = ecs::QueryExecType::Parallel;
	parTask.itemCntFn = [](void*) -> uint32_t {
		return 8U;
	};
	parTask.invokeParFn = [](void* pCtx, ecs::ExecRange range, ecs::WorkerExecCtx& workerCtx) {
		auto& s = *static_cast<TaskState*>(pCtx);
		auto& cmds = workerCtx.cmd_buffer();
		for (uint32_t i = range.idxStart; i < range.idxEnd; ++i) {
			s.parSum.fetch_add(i + 1U, std::memory_order_relaxed);
			cmds.add<GraphTag>((*s.pEntities)[i]);
		}
	};
	parTask.writes = std::span<const ecs::Entity>(taskWrites, 2);
	parTask.structural = true;
	const auto hParTask = graph.add_task(parTask);

	// 4. Query node reading GraphTag (conflicts structurally with hParTask -> placed in later visibility phase!)
	const auto hTagQuery = graph.add_query(
			qTagCheck,
			[&](ecs::Iter& it) {
				state.tagHits += it.size();
			},
			ecs::QueryExecType::Default);

	// 5. MainThread custom task reading customRes (exclusive phase on coordinator).
	const ecs::Entity mainReads[1] = {customRes};
	ecs::ExecTaskDesc mainTask{};
	mainTask.pCtx = &state;
	mainTask.mode = ecs::ExecTaskMode::MainThread;
	mainTask.reads = std::span<const ecs::Entity>(mainReads, 1);
	mainTask.invokeFn = [](void* pCtx, ecs::WorkerExecCtx* pWorkerCtx) {
		auto& s = *static_cast<TaskState*>(pCtx);
		CHECK(pWorkerCtx == nullptr);
		CHECK(std::this_thread::get_id() == s.coordinatorTid);
		++s.mainThreadRuns;
	};
	const auto hMainTask = graph.add_task(mainTask);
	CHECK(hQuery.valid());
	CHECK(hSys.valid());
	CHECK(hParTask.valid());
	CHECK(hTagQuery.valid());
	CHECK(hMainTask.valid());

	// Cycle check on a separate graph:
	{
		ecs::ExecGraph cyclic(wld);
		auto a = cyclic.add_query(qAddAcc, [](ecs::Iter&) {});
		auto b = cyclic.add_query(qTagCheck, [](ecs::Iter&) {});
		CHECK(cyclic.dep({a, b, true}));
		CHECK(cyclic.dep({b, a, true}));
		CHECK(cyclic.compile() == ecs::ExecGraph::Result::Cycle);
	}

	// Compile once and verify steady-state compilation stays clean.
	CHECK(graph.compile() == ecs::ExecGraph::Result::Completed);
	CHECK(graph.compiled());
	CHECK(graph.phase_cnt() >= 3U);

	// Push mode run #1 (uses World::sched()):
	CHECK(graph.run() == ecs::ExecGraph::Result::Completed);
	CHECK(graph.compiled());
	CHECK(wld.get<Position>(entities[0]).x == doctest::Approx(6.0f)); // (1 + 2) * 2
	CHECK(systemVisits.load(std::memory_order_relaxed) == Count);
	CHECK(state.parSum.load(std::memory_order_relaxed) == 36U); // 1..8
	CHECK(state.tagHits == 8U);
	CHECK(state.mainThreadRuns == 1U);

	// Pull mode run #2 (external std::thread pool driving phases directly without ecs::Sched!):
	ecs::ExecPool extPool(wld, 4);
	for (uint32_t p = 0; p < graph.phase_cnt(); ++p) {
		if (graph.phase_is_main_thread(p)) {
			CHECK(graph.run_main_thread_phase(p) == ecs::ExecGraph::Result::Completed);
			continue;
		}

		ecs::ExecScope scope(wld, {&extPool, false});
		ecs::ExecGraph::PreparedPhase phase;
		CHECK(graph.prepare_phase(p, scope, phase) == ecs::QueryJobStatus::Ready);

		const auto nodes = phase.nodes();
		const auto deps = phase.deps();
		const auto n = (uint32_t)nodes.size();

		// Simple topological wave runner using raw std::threads (respecting intra-phase DAG deps).
		cnt::darray<uint8_t> done;
		done.resize(n, 0);
		uint32_t remaining = n;
		while (remaining > 0) {
			cnt::darray<uint32_t> ready;
			for (uint32_t i = 0; i < n; ++i) {
				if (done[i] != 0)
					continue;
				bool allDepsDone = true;
				for (const auto& edge: deps) {
					if (edge.secondLocalIdx == i && done[edge.firstLocalIdx] == 0) {
						allDepsDone = false;
						break;
					}
				}
				if (allDepsDone)
					ready.push_back(i);
			}
			CHECK(!ready.empty());

			// Dispatch ready wave across external std::threads (splitting multi-item nodes into 2 halves!).
			cnt::darray<std::thread> threads;
			uint32_t nextSlot = 0;
			for (const auto localIdx: ready) {
				const auto items = nodes[localIdx].itemCnt;
				if (items == 0)
					continue;
				if (nodes[localIdx].pWork != nullptr)
					CHECK(nodes[localIdx].pWork->batch_cnt() == items);
				if (items >= 2 && nextSlot + 2 <= extPool.worker_cnt()) {
					const uint32_t mid = items / 2;
					const uint32_t s0 = nextSlot++;
					const uint32_t s1 = nextSlot++;
					threads.push_back(std::thread([&, localIdx, mid, s0]() {
						phase.run_range(localIdx, {0, mid}, extPool.worker(s0));
					}));
					threads.push_back(std::thread([&, localIdx, mid, items, s1]() {
						phase.run_range(localIdx, {mid, items}, extPool.worker(s1));
					}));
				} else {
					const uint32_t s0 = nextSlot++ % extPool.worker_cnt();
					threads.push_back(std::thread([&, localIdx, s0]() {
						phase.run_node(localIdx, extPool.worker(s0));
					}));
				}
			}
			for (auto& t: threads)
				t.join();
			for (const auto localIdx: ready) {
				done[localIdx] = 1;
				--remaining;
			}
		}

		CHECK(scope.commit());
	}

	CHECK(wld.get<Position>(entities[0]).x == doctest::Approx(16.0f)); // (6 + 2) * 2
	CHECK(systemVisits.load(std::memory_order_relaxed) == Count * 2U);
	CHECK(state.parSum.load(std::memory_order_relaxed) == 72U);
	CHECK(state.tagHits == 16U);
	CHECK(state.mainThreadRuns == 2U);
}

TEST_CASE("ECS - World teardown and queries survive post-TLS process exit fallback") {
	// Simulates a static-duration World being destroyed during exit() after main-thread
	// thread_local destructors have already torn down ThreadQueryMatchScratch.
	auto& tlsDestroyed = ecs::detail::thread_query_match_scratch_destroyed();
	const bool prevDestroyed = tlsDestroyed;
	struct Guard {
		bool& flag;
		bool prev;
		~Guard() {
			flag = prev;
		}
	} guard{tlsDestroyed, prevDestroyed};

	{
		ecs::World w;
		const auto e = w.add();
		w.add<Position>(e, {1.0f, 2.0f, 3.0f});
		w.system().all<const Position>().on_each([](const Position&) {});

		// Flip the post-TLS flag before teardown/query matching runs.
		tlsDestroyed = true;

		uint32_t matched = 0;
		w.query().all<const Position>().each([&](const Position&) {
			++matched;
		});
		CHECK(matched == 1U);
		// World::~World() -> teardown() -> systems_done() -> query_match_scratch_acquire()
		// must use World-owned fallback storage cleanly without touching destroyed TLS.
	}
}

TEST_CASE("ECS - Query::compile() and systems_run() sync retained queries for parallel workers") {
	ecs::World world;

	// Compile retained cached queries at construction on the coordinator before any worker runs.
	auto qPos = world.query().all<const Position>().compile();
	auto qGrouped = world.query().all<const Position>().group_by(ecs::ChildOf).compile();
	CHECK(qPos.id() != ecs::QueryIdBad);
	CHECK(qPos.is_cached());
	CHECK(qGrouped.id() != ecs::QueryIdBad);
	CHECK(qGrouped.is_cached());

	const auto grpA = world.add();
	const auto grpB = world.add();
	const auto e0 = world.add();
	world.add<Position>(e0, {1.0f, 0.0f, 0.0f});
	world.child(e0, grpA);

	struct ParallelTickTag {};
	const auto tick = world.add();
	world.add<ParallelTickTag>(tick);

	std::atomic_uint32_t posSum{0};
	std::atomic_uint32_t grpASum{0};
	std::atomic_uint32_t siblingRuns{0};

	// Two independent parallel systems in the same batch: one iterates compiled retained queries
	// (ungrouped + grouped), the other runs concurrently alongside it on ThreadPool workers.
	world.system()
			.all<ParallelTickTag>()
			.mode(ecs::QueryExecType::Parallel)
			.on_each([&](ecs::Iter&) {
				qPos.each([&](const Position& p) {
					posSum.fetch_add((uint32_t)p.x, std::memory_order_relaxed);
				});
				qGrouped.group_id(grpA).each([&](const Position& p) {
					grpASum.fetch_add((uint32_t)p.x, std::memory_order_relaxed);
				});
			});
	world.system()
			.all<ParallelTickTag>()
			.mode(ecs::QueryExecType::Parallel)
			.on_each([&](ecs::Iter&) {
				siblingRuns.fetch_add(1U, std::memory_order_relaxed);
			});

	// Run multiple ticks before and after introducing a brand-new archetype so run_system_schedule()
	// exercises both the dirty sync path and the O(1) clean fast path.
	for (uint32_t i = 0; i < 4; ++i)
		world.systems_run();
	CHECK(posSum.load(std::memory_order_relaxed) == 4U);
	CHECK(grpASum.load(std::memory_order_relaxed) == 4U);
	CHECK(siblingRuns.load(std::memory_order_relaxed) == 4U);

	// Add a brand-new archetype (Position + Acceleration + ChildOf grpA) and a second group (grpB)
	// without manually calling world.sync_queries().
	const auto e1 = world.add();
	world.add<Position>(e1, {2.0f, 0.0f, 0.0f});
	world.add<Acceleration>(e1, {3.0f, 0.0f, 0.0f});
	world.child(e1, grpA);
	const auto e2 = world.add();
	world.add<Position>(e2, {5.0f, 0.0f, 0.0f});
	world.child(e2, grpB);

	for (uint32_t i = 0; i < 4; ++i)
		world.systems_run();
	CHECK(posSum.load(std::memory_order_relaxed) == 4U + 4U * (1U + 2U + 5U));
	CHECK(grpASum.load(std::memory_order_relaxed) == 4U + 4U * (1U + 2U));
	CHECK(siblingRuns.load(std::memory_order_relaxed) == 8U);

	// Also verify explicit worker execution inside a frozen ExecScope with a compiled query.
	world.sync_queries();
	std::atomic_uint32_t workerSum{0};
	{
		ecs::ExecScope scope(world);
		std::thread worker([&]() {
			qPos.each([&](const Position& p) {
				workerSum.fetch_add((uint32_t)p.x, std::memory_order_relaxed);
			});
		});
		worker.join();
		CHECK(scope.commit());
	}
	CHECK(workerSum.load(std::memory_order_relaxed) == 8U);
}

#if GAIA_SYSTEMS_ENABLED

TEST_CASE("Multithreading - Concurrent parallel systems commit OnSet, sorted invalidation, and CmdBufferST") {
	struct BatchCompA {
		uint32_t v = 0;
	};
	struct BatchCompB {
		uint32_t v = 0;
	};
	struct BatchSortKey {
		int32_t key = 0;
	};
	struct BatchSpawnedTag {};

	TestWorld twld;
	(void)wld.add<BatchSpawnedTag>();

	// Create 1 chunk for BatchCompA and 20 distinct archetypes/chunks for BatchCompB + BatchSortKey
	// so parallel systems run concurrently with unequal batch counts.
	const auto ea = wld.add();
	wld.add<BatchCompA>(ea, {1U});

	constexpr uint32_t GroupBCount = 20;
	cnt::darr<ecs::Entity> bEntities;
	for (uint32_t i = 0; i < GroupBCount; ++i) {
		const auto uniqueTag = wld.add();
		const auto eb = wld.add();
		wld.add<BatchCompB>(eb, {i + 1U});
		wld.add<BatchSortKey>(eb, {(int32_t)(GroupBCount - i)});
		wld.add(eb, uniqueTag);
		bEntities.push_back(eb);
	}

	uint32_t onSetACnt = 0;
	uint32_t onSetBCnt = 0;
	wld.observer().event(ecs::ObserverEvent::OnSet).all<BatchCompA>().on_each([&](const BatchCompA&) {
		++onSetACnt;
	});
	wld.observer().event(ecs::ObserverEvent::OnSet).all<BatchCompB>().on_each([&](const BatchCompB&) {
		++onSetBCnt;
	});

	const auto sortDesc = []([[maybe_unused]] const ecs::World& world, const void* p0, const void* p1) {
		const auto a = static_cast<const BatchSortKey*>(p0)->key;
		const auto b = static_cast<const BatchSortKey*>(p1)->key;
		return (a < b) ? -1 : ((a > b) ? 1 : 0);
	};
	auto qSorted = wld.query().all<BatchSortKey>().sort_by<BatchSortKey>(sortDesc).compile();

	// Prime the sorted cache before parallel writes mutate BatchSortKey.
	cnt::darr<int32_t> sortedBefore;
	qSorted.each([&](const BatchSortKey& s) {
		sortedBefore.push_back(s.key);
	});
	CHECK(sortedBefore.size() == GroupBCount);
	CHECK(sortedBefore[0] == 1);
	CHECK(sortedBefore.back() == (int32_t)GroupBCount);

	// Disjoint parallel systems in the same systems_run() batch:
	// - sysA writes BatchCompA (1 batch) + notifies OnSet<BatchCompA>
	// - sysB writes BatchCompB (20 batches) + notifies OnSet<BatchCompB> + emits cmd_buffer_st()
	// - sysSort inverts BatchSortKey across 20 batches so sorted query invalidation must propagate
	wld.system()
			.all<BatchCompA&>()
			.mode(ecs::QueryExecType::Parallel)
			.on_each([](BatchCompA& a) {
				++a.v;
			});
	wld.system()
			.all<BatchCompB&>()
			.mode(ecs::QueryExecType::Parallel)
			.on_each([](ecs::Iter& it) {
				auto bs = it.view_mut<BatchCompB>(0);
				auto entities = it.view<ecs::Entity>();
				auto& cmd = it.cmd_buffer_st();
				GAIA_FOR(it.size()) {
					++bs[i].v;
					cmd.add<BatchSpawnedTag>(entities[i]);
				}
			});
	wld.system()
			.all<BatchSortKey&>()
			.mode(ecs::QueryExecType::Parallel)
			.on_each([](BatchSortKey& s) {
				s.key = -s.key;
			});

	wld.systems_run();

	CHECK(wld.get<BatchCompA>(ea).v == 2U);
	CHECK(onSetACnt == 1U);
	CHECK(onSetBCnt == GroupBCount);
	for (uint32_t i = 0; i < GroupBCount; ++i) {
		CHECK(wld.get<BatchCompB>(bEntities[i]).v == i + 2U);
		CHECK(wld.has<BatchSpawnedTag>(bEntities[i]));
	}

	cnt::darr<int32_t> sortedAfter;
	qSorted.each([&](const BatchSortKey& s) {
		sortedAfter.push_back(s.key);
	});
	CHECK(sortedAfter.size() == GroupBCount);
	CHECK(sortedAfter[0] == -(int32_t)GroupBCount);
	CHECK(sortedAfter.back() == -1);
}

struct MtNfSeedTag {
	GAIA_STORAGE(DontFragment);
};
struct MtNfSeedVal {
	GAIA_STORAGE(DontFragment);
	uint32_t val = 0;
};

TEST_CASE("Multithreading - Parallel EntitySeed, first-run Iter grouped systems, and uquery") {
	struct DensePos {
		uint32_t val = 0;
	};
	struct SiblingWork {
		uint32_t val = 0;
	};

	TestWorld twld;

	const auto grpA = wld.add();
	const auto grpB = wld.add();
	const auto grpEmpty = wld.add();

	constexpr uint32_t N = 12;
	for (uint32_t i = 0; i < N; ++i) {
		const auto e = wld.add();
		wld.add<DensePos>(e, {i + 1U});
		if (i < 5U) {
			wld.child(e, grpA);
			wld.add<MtNfSeedTag>(e);
			wld.add<MtNfSeedVal>(e, {10U + i});
		} else {
			wld.child(e, grpB);
		}

		const auto es = wld.add();
		wld.add<SiblingWork>(es, {1U});
	}

	std::atomic_uint32_t entitySeedIterSum{0};
	std::atomic_uint32_t entitySeedTypedCnt{0};
	std::atomic_uint32_t firstRunGroupedIterSum{0};
	std::atomic_uint32_t emptyGroupIterCnt{0};
	std::atomic_uint32_t emptyGroupTypedCnt{0};
	std::atomic_uint32_t siblingWorkCnt{0};

	// Sibling parallel system runs alongside EntitySeed and grouped systems in one batch.
	wld.system()
			.all<SiblingWork>()
			.mode(ecs::QueryExecType::Parallel)
			.on_each([&](SiblingWork s) {
				siblingWorkCnt.fetch_add(s.val, std::memory_order_relaxed);
			});

	// EntitySeed via DontFragment tag + payload on both Iter& and typed callbacks.
	wld.system()
			.all<MtNfSeedTag>()
			.all<MtNfSeedVal>()
			.mode(ecs::QueryExecType::Parallel)
			.on_each([&](ecs::Iter& it) {
				auto vals = it.view_any<MtNfSeedVal>(1);
				GAIA_FOR(it.size())
					entitySeedIterSum.fetch_add(vals[i].val, std::memory_order_relaxed);
			});
	wld.system()
			.all<MtNfSeedTag>()
			.mode(ecs::QueryExecType::Parallel)
			.on_each([&](ecs::Entity) {
				entitySeedTypedCnt.fetch_add(1U, std::memory_order_relaxed);
			});

	// First-run Iter& grouped system WITHOUT pre-compiling: run_system_schedule() must compile before sync_queries().
	wld.system()
			.all<DensePos>()
			.group_by(ecs::ChildOf)
			.group_id(grpA)
			.mode(ecs::QueryExecType::Parallel)
			.on_each([&](ecs::Iter& it) {
				auto pos = it.view<DensePos>(0);
				GAIA_FOR(it.size())
					firstRunGroupedIterSum.fetch_add(pos[i].val, std::memory_order_relaxed);
			});

	// Empty selected group in both Iter& and typed parallel systems must return Empty (0 matches).
	wld.system()
			.all<DensePos>()
			.group_by(ecs::ChildOf)
			.group_id(grpEmpty)
			.mode(ecs::QueryExecType::Parallel)
			.on_each([&](ecs::Iter& it) {
				emptyGroupIterCnt.fetch_add(it.size(), std::memory_order_relaxed);
			});
	wld.system()
			.all<DensePos>()
			.group_by(ecs::ChildOf)
			.group_id(grpEmpty)
			.mode(ecs::QueryExecType::Parallel)
			.on_each([&](const DensePos&) {
				emptyGroupTypedCnt.fetch_add(1U, std::memory_order_relaxed);
			});

	wld.systems_run();

	// 10 + 11 + 12 + 13 + 14 = 60; 1 + 2 + 3 + 4 + 5 = 15
	CHECK(siblingWorkCnt.load(std::memory_order_relaxed) == N);
	CHECK(entitySeedIterSum.load(std::memory_order_relaxed) == 60U);
	CHECK(entitySeedTypedCnt.load(std::memory_order_relaxed) == 5U);
	CHECK(firstRunGroupedIterSum.load(std::memory_order_relaxed) == 15U);
	CHECK(emptyGroupIterCnt.load(std::memory_order_relaxed) == 0U);
	CHECK(emptyGroupTypedCnt.load(std::memory_order_relaxed) == 0U);

	// Uncached grouped query via .job() and inside frozen ExecScope via .each() / .count().
	auto uGroupedIter = wld.uquery().all<DensePos>().group_by(ecs::ChildOf).group_id(grpA);
	auto uGroupedTyped = wld.uquery().all<DensePos>().group_by(ecs::ChildOf).group_id(grpA);
	auto uGroupedEmpty = wld.uquery().all<DensePos>().group_by(ecs::ChildOf).group_id(grpEmpty);

	std::atomic_uint32_t uJobSum{0};
	auto jh = uGroupedTyped.job([&](const DensePos& p) {
		uJobSum.fetch_add(p.val, std::memory_order_relaxed);
	});
	jh.submit();
	jh.wait();
	jh.del();
	CHECK(uJobSum.load(std::memory_order_relaxed) == 15U);

	std::atomic_uint32_t uFrozenIterSum{0};
	std::atomic_uint32_t uFrozenEmptyCnt{0};
	{
		ecs::ExecScope scope(wld);
		uGroupedIter.each([&](ecs::Iter& it) {
			auto pos = it.view<DensePos>(0);
			GAIA_FOR(it.size())
				uFrozenIterSum.fetch_add(pos[i].val, std::memory_order_relaxed);
		});
		uFrozenEmptyCnt.store(uGroupedEmpty.count(), std::memory_order_relaxed);
		CHECK(scope.commit());
	}
	CHECK(uFrozenIterSum.load(std::memory_order_relaxed) == 15U);
	CHECK(uFrozenEmptyCnt.load(std::memory_order_relaxed) == 0U);

	// arr() on a grouped query respects selected group.
	cnt::darray<ecs::Entity> arrA;
	uGroupedTyped.arr(arrA);
	CHECK(arrA.size() == 5U);
}

TEST_CASE("Multithreading - WorkerExecCtx::record_version does not coalesce distinct versions") {
	TestWorld twld;
	uint32_t versions[4]{0U, 0U, 0U, 0U};

	{
		ecs::ExecScope scope(wld);
		auto& worker = scope.pool().worker(0);
		worker.record_version(versions, 0U, 11U);
		worker.record_version(versions, 1U, 22U);
		worker.record_version(versions, 2U, 22U);
		CHECK(scope.commit());
	}

	CHECK(versions[0] == 0U);
	CHECK(versions[1] == 11U);
	CHECK(versions[2] == 22U);
	CHECK(versions[3] == 22U);
}

TEST_CASE("Multithreading - Conflicting sort_by parallel systems and ExecGraph preserve each sort order") {
	TestWorld twld;

	for (const float x: {3.0f, 1.0f, 4.0f, 2.0f}) {
		const auto e = wld.add();
		wld.add<Position>(e, {x, 0.0f, 0.0f});
	}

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

	mt::SpinLock lock;
	cnt::darr<float> ascObserved;
	cnt::darr<float> descObserved;
	const auto sysAsc = wld.system()
													.all<Position>()
													.mode(ecs::QueryExecType::Parallel)
													.on_each([&](ecs::Iter& it) {
														core::lock_scope guard(lock);
														auto pos = it.view<Position>(0);
														GAIA_EACH(it) ascObserved.push_back(pos[i].x);
													})
													.entity();
	wld.acc_mut(sysAsc).smut<ecs::System_>().query.sort_by<Position>(sortAsc);
	const auto sysDesc = wld.system()
													 .all<Position>()
													 .mode(ecs::QueryExecType::Parallel)
													 .on_each([&](ecs::Iter& it) {
														 core::lock_scope guard(lock);
														 auto pos = it.view<Position>(0);
														 GAIA_EACH(it) descObserved.push_back(pos[i].x);
													 })
													 .entity();
	wld.acc_mut(sysDesc).smut<ecs::System_>().query.sort_by<Position>(sortDesc);

	// Run multiple ticks to verify both cold and already-compiled schedule paths.
	for (uint32_t tick = 0; tick < 3U; ++tick) {
		ascObserved.clear();
		descObserved.clear();
		wld.systems_run();

		CHECK(ascObserved.size() == 4U);
		if (ascObserved.size() == 4U) {
			CHECK(ascObserved[0] == doctest::Approx(1.0f));
			CHECK(ascObserved[1] == doctest::Approx(2.0f));
			CHECK(ascObserved[2] == doctest::Approx(3.0f));
			CHECK(ascObserved[3] == doctest::Approx(4.0f));
		}

		CHECK(descObserved.size() == 4U);
		if (descObserved.size() == 4U) {
			CHECK(descObserved[0] == doctest::Approx(4.0f));
			CHECK(descObserved[1] == doctest::Approx(3.0f));
			CHECK(descObserved[2] == doctest::Approx(2.0f));
			CHECK(descObserved[3] == doctest::Approx(1.0f));
		}
	}

	// Verify ExecGraph separates conflicting sorted queries across visibility phases.
	auto qAsc = wld.query().all<Position>().sort_by<Position>(sortAsc);
	auto qDesc = wld.query().all<Position>().sort_by<Position>(sortDesc);
	cnt::darr<float> graphAsc;
	cnt::darr<float> graphDesc;

	ecs::ExecGraph graph(wld);
	const auto hAsc = graph.add_query(
			qAsc,
			[&](ecs::Iter& it) {
				core::lock_scope guard(lock);
				auto pos = it.view<Position>(0);
				GAIA_EACH(it) graphAsc.push_back(pos[i].x);
			},
			ecs::QueryExecType::Parallel);
	const auto hDesc = graph.add_query(
			qDesc,
			[&](ecs::Iter& it) {
				core::lock_scope guard(lock);
				auto pos = it.view<Position>(0);
				GAIA_EACH(it) graphDesc.push_back(pos[i].x);
			},
			ecs::QueryExecType::Parallel);
	CHECK(hAsc.valid());
	CHECK(hDesc.valid());
	CHECK(graph.compile() == ecs::ExecGraph::Result::Completed);
	CHECK(graph.phase_cnt() >= 2U);

	for (uint32_t tick = 0; tick < 2U; ++tick) {
		graphAsc.clear();
		graphDesc.clear();
		CHECK(graph.run() == ecs::ExecGraph::Result::Completed);
		CHECK(graphAsc.size() == 4U);
		CHECK(graphDesc.size() == 4U);
		if (graphAsc.size() == 4U) {
			CHECK(graphAsc[0] == doctest::Approx(1.0f));
			CHECK(graphAsc[1] == doctest::Approx(2.0f));
			CHECK(graphAsc[2] == doctest::Approx(3.0f));
			CHECK(graphAsc[3] == doctest::Approx(4.0f));
		}
		if (graphDesc.size() == 4U) {
			CHECK(graphDesc[0] == doctest::Approx(4.0f));
			CHECK(graphDesc[1] == doctest::Approx(3.0f));
			CHECK(graphDesc[2] == doctest::Approx(2.0f));
			CHECK(graphDesc[3] == doctest::Approx(1.0f));
		}
	}

	// Verify QueryJobBatch inserts a visibility completion boundary between conflicting sorted queries.
	cnt::darr<float> batchAsc;
	cnt::darr<float> batchDesc;
	ecs::QueryJobBatch batch(wld);
	batch.add(qAsc, [&](ecs::Iter& it) {
		core::lock_scope guard(lock);
		auto pos = it.view<Position>(0);
		GAIA_EACH(it) batchAsc.push_back(pos[i].x);
	});
	batch.add(qDesc, [&](ecs::Iter& it) {
		core::lock_scope guard(lock);
		auto pos = it.view<Position>(0);
		GAIA_EACH(it) batchDesc.push_back(pos[i].x);
	});
	CHECK(batch.run() == ecs::QueryJobBatch::Result::Completed);
	CHECK(batchAsc.size() == 4U);
	CHECK(batchDesc.size() == 4U);
	if (batchAsc.size() == 4U) {
		CHECK(batchAsc[0] == doctest::Approx(1.0f));
		CHECK(batchAsc[1] == doctest::Approx(2.0f));
		CHECK(batchAsc[2] == doctest::Approx(3.0f));
		CHECK(batchAsc[3] == doctest::Approx(4.0f));
	}
	if (batchDesc.size() == 4U) {
		CHECK(batchDesc[0] == doctest::Approx(4.0f));
		CHECK(batchDesc[1] == doctest::Approx(3.0f));
		CHECK(batchDesc[2] == doctest::Approx(2.0f));
		CHECK(batchDesc[3] == doctest::Approx(1.0f));
	}
}

#endif

TEST_CASE("Multithreading - Parse hybrid processor CPU lists") {
	CHECK(mt::detail::cpu_list_count("0-3,5,7-9\n") == 8);
	CHECK(mt::detail::cpu_list_count("12") == 1);
	CHECK(mt::detail::cpu_list_count("") == 0);
	CHECK(mt::detail::cpu_list_count("1-0") == 0);
	CHECK(mt::detail::cpu_list_count("0-3,3-5") == 0);
	CHECK(mt::detail::cpu_list_count("3-") == 0);
	CHECK(mt::detail::cpu_list_count("4294967296") == 0);
}

#if GAIA_ECS_TEST_HOOKS
TEST_CASE("Multithreading - MPMC readiness survives both sequence boundaries") {
	for (auto start: {UINT32_MAX, (uint32_t)INT32_MAX}) {
		mt::MpmcQueue<uint32_t, 4> queue(start);
		GAIA_FOR(8) {
			CHECK(queue.empty());
			CHECK(queue.try_push(i));
			CHECK_FALSE(queue.empty());
			uint32_t out = 0;
			CHECK(queue.try_pop(out));
			CHECK(out == i);
		}
	}
}
#endif

TEST_CASE("Multithreading - Job containers own outgoing dependency arrays") {
	mt::JobContainer a{}, b{};
	a.edges.pDeps = mem::AllocHelper::alloc<mt::JobHandle>(2);
	a.edges.depCnt = 2;
	b.edges.pDeps = mem::AllocHelper::alloc<mt::JobHandle>(3);
	b.edges.depCnt = 3;
	const auto* edges = a.edges.pDeps;
	b = GAIA_MOV(a);
	CHECK(a.edges.depCnt == 0);
	CHECK(b.edges.depCnt == 2);
	CHECK(b.edges.pDeps == edges);
}

TEST_CASE("Multithreading - Waiting on an old generation ignores an unsubmitted replacement") {
	auto& tp = mt::ThreadPool::get();
	tp.set_background_workers(0);
	tp.set_max_workers(1, 1);
	mt::Job first;
	first.func = [] {};
	const auto old = tp.sched(GAIA_MOV(first));
	tp.wait(old);
	mt::Job next;
	next.flags = mt::JobCreationFlags::ManualDelete;
	const auto replacement = tp.add(GAIA_MOV(next));
	CHECK(old.id() == replacement.id());
	CHECK(old.gen() != replacement.gen());
	tp.wait(old);
	tp.del(replacement);
}

TEST_CASE("Multithreading - Reset skips automatic jobs while rearming manual jobs") {
	auto& tp = mt::ThreadPool::get();
	tp.set_max_workers(2, 2);
	std::atomic_uint32_t calls{0};
	mt::Job manual;
	manual.flags = mt::JobCreationFlags::ManualDelete;
	manual.func = [&] { ++calls; };
	const auto retained = tp.add(GAIA_MOV(manual));
	GAIA_FOR(128) {
		mt::Job automatic;
		automatic.func = [&] { ++calls; };
		mt::JobHandle handles[] = {tp.add(GAIA_MOV(automatic)), retained};
		tp.submit(std::span(handles));
		tp.reset(std::span(handles));
	}
	tp.del(retained);
	CHECK(calls.load() == 256);
}

TEST_CASE("Multithreading - Pool reconfiguration drains frame and background dependency chains") {
	auto& tp = mt::ThreadPool::get();
	tp.set_background_workers(0);
	tp.set_max_workers(1, 1);
	std::atomic_uint32_t calls{0};
	mt::Job a, b, c;
	a.func = [&] { ++calls; };
	b.func = [&] { ++calls; };
	c.func = [&] { ++calls; };
	b.flags = mt::JobCreationFlags::Background;
	const auto first = tp.add(GAIA_MOV(a));
	const auto second = tp.add(GAIA_MOV(b));
	const auto third = tp.add(GAIA_MOV(c));
	tp.dep(first, second);
	tp.dep(second, third);
	tp.submit(third);
	tp.submit(second);
	tp.submit(first);
	tp.set_max_workers(3, 1);
	CHECK(calls.load() == 3);

	std::atomic_bool lowExited{false};
	mt::WorkerHooks hooks{};
	hooks.pCtx = &lowExited;
	hooks.onExit = [](void* ctx, uint32_t idx) {
		if (idx == 2)
			((std::atomic_bool*)ctx)->store(true);
	};
	tp.set_worker_hooks(hooks);
	std::atomic_bool started{false};
	mt::Job high, low;
	high.func = [&] {
		started.store(true);
		while (!lowExited.load())
			std::this_thread::yield();
	};
	low.priority = mt::JobPriority::Low;
	low.func = [&] { ++calls; };
	const auto source = tp.add(GAIA_MOV(high));
	const auto target = tp.add(GAIA_MOV(low));
	tp.dep(source, target);
	tp.submit(target);
	tp.submit(source);
	while (!started.load())
		std::this_thread::yield();
	tp.set_worker_hooks({});
	CHECK(calls.load() == 4);
}

#if GAIA_ECS_TEST_HOOKS
TEST_CASE("Multithreading - Worker completion wakes a waiter on an unstaffed queue") {
	auto& tp = mt::ThreadPool::get();
	tp.set_background_workers(0);
	for (const bool background: {false, true}) {
		tp.set_max_workers(2, background ? 1U : 0U);
		std::atomic_bool running{false};
		std::atomic_bool ran{false};
		mt::Job source, target;
		source.priority = background ? mt::JobPriority::High : mt::JobPriority::Low;
		source.func = [&] {
			running.store(true);
			while (!tp.test_has_waiter())
				std::this_thread::yield();
		};
		target.flags = background ? mt::JobCreationFlags::Background : mt::JobCreationFlags::Default;
		target.func = [&] { ran.store(true); };
		const auto a = tp.add(GAIA_MOV(source));
		const auto b = tp.add(GAIA_MOV(target));
		tp.dep(a, b);
		tp.submit(b);
		tp.submit(a);
		while (!running.load())
			std::this_thread::yield();
		tp.wait(b);
		CHECK(ran.load());
	}
}
#endif

TEST_CASE("Multithreading - Stealing during repeated mixed priority startup") {
	auto& tp = mt::ThreadPool::get();
	tp.set_background_workers(1);
	std::atomic_uint32_t count{0};
	GAIA_FOR(12) {
		tp.set_max_workers(5, i % 5);
		mt::Job high, low;
		high.func = [&] { ++count; };
		low.priority = mt::JobPriority::Low;
		low.func = [&] { ++count; };
		const auto a = tp.sched(GAIA_MOV(high));
		const auto b = tp.sched(GAIA_MOV(low));
		tp.wait(a);
		tp.wait(b);
	}
	CHECK(count.load() == 24);
	tp.set_background_workers(0);
	tp.set_max_workers(tp.hw_thread_cnt(), tp.hw_thread_cnt());
}

TEST_CASE("Multithreading - SemaphoreFast initial count") {
	mt::SemaphoreFast sem(2);
	sem.wait();
	sem.wait();
	sem.release(1);
	sem.wait();
	CHECK(true);
}

TEST_CASE("Multithreading - Event is non-copyable and non-movable") {
	static_assert(!std::is_copy_constructible_v<mt::Event>);
	static_assert(!std::is_copy_assignable_v<mt::Event>);
	static_assert(!std::is_move_constructible_v<mt::Event>);
	static_assert(!std::is_move_assignable_v<mt::Event>);
	CHECK(true);
}

TEST_CASE("ECS - Custom ExecPool deferred drain") {
	TestWorld twld;
	(void)wld.add<Acceleration>();
	const auto e = wld.add();
	wld.add<Position>(e, {1.0f, 0.0f, 0.0f});

	ecs::ExecPool customPool(wld, 2);
	auto qOuter = wld.query().all<Position>();
	auto q = wld.query().all<Position&>();
	wld.sync_queries();
	ecs::QueryWork work;

	// Hold an outer World lock via an outer query iteration while ExecScope uses a custom ExecPool.
	qOuter.each([&](ecs::Iter&) {
		ecs::ExecScopeDesc desc{};
		desc.pPool = &customPool;
		desc.syncQueries = false;
		ecs::ExecScope scope(wld, desc);
		CHECK(work.prepare(q) == ecs::QueryJobStatus::Ready);
		auto& worker = customPool.worker(0);
		work.run_range({0, work.batch_cnt()}, worker, [&](ecs::Iter& it) {
			auto pv = it.view_mut<Position>();
			pv[0].x = 42.0f;
			worker.cmd_buffer().add<Acceleration>(it.view<ecs::Entity>()[0], {7.0f, 8.0f, 9.0f});
		});
		CHECK(scope.commit());
		// Outer lock still held: deferred command has not replayed yet.
		CHECK_FALSE(wld.has<Acceleration>(e));
	});

	// Releasing the outer lock must drain the custom ExecPool's deferred command slices.
	CHECK(wld.has<Acceleration>(e));
	CHECK(wld.get<Acceleration>(e).x == 7.0f);
	CHECK(wld.get<Position>(e).x == 42.0f);
}

TEST_CASE("ECS - ExecGraph task to sorted query barrier") {
	TestWorld twld;
	cnt::darray<ecs::Entity> ents;
	GAIA_FOR(16) {
		const auto e = wld.add();
		wld.add<Position>(e, {(float)(16 - i), 0.0f, 0.0f});
		ents.push_back(e);
	}

	const ecs::Entity posId = wld.add<Position>().entity;
	auto qSorted = wld.query().all<Position>().sort_by<Position>([](const ecs::World&, const void* a, const void* b) {
		const auto& pa = *static_cast<const Position*>(a);
		const auto& pb = *static_cast<const Position*>(b);
		return pa.x < pb.x ? -1 : (pa.x > pb.x ? 1 : 0);
	});
	// Prime initial sort order (1..16)
	CHECK(qSorted.count() == 16);

	struct SortTaskCtx {
		ecs::World* pWorld;
		cnt::darray<ecs::Entity>* pEnts;
		cnt::darray<float> seen;
	};
	SortTaskCtx ctx{&wld, &ents, {}};

	ecs::ExecGraph graph(wld);
	ecs::ExecTaskDesc task{};
	task.pCtx = &ctx;
	task.mode = ecs::ExecTaskMode::Serial;
	task.execType = ecs::QueryExecType::Parallel;
	task.writes = std::span<const ecs::Entity>(&posId, 1);
	task.invokeFn = [](void* p, ecs::WorkerExecCtx*) {
		auto& c = *static_cast<SortTaskCtx*>(p);
		// Flip sort keys so e0 becomes largest and e15 becomes smallest.
		GAIA_EACH(*c.pEnts) {
			c.pWorld->sset<Position>((*c.pEnts)[i]) = {(float)(i + 100), 0.0f, 0.0f};
			c.pWorld->modify<Position, false>((*c.pEnts)[i]);
		}
	};
	const auto hTask = graph.add_task(task);
	const auto hQuery = graph.add_query(
			qSorted,
			[&](const Position& p) {
				ctx.seen.push_back(p.x);
			},
			ecs::QueryExecType::Default);
	CHECK(hTask.valid());
	CHECK(hQuery.valid());
	CHECK(graph.compile() == ecs::ExecGraph::Result::Completed);
	// Task writing Position -> sorted Query reading Position must be split across visibility phases.
	CHECK(graph.phase_cnt() >= 2U);
	CHECK(graph.run() == ecs::ExecGraph::Result::Completed);
	CHECK(ctx.seen.size() == 16U);
	for (uint32_t i = 1; i < ctx.seen.size(); ++i)
		CHECK(ctx.seen[i - 1] <= ctx.seen[i]);
}

TEST_CASE("ECS - ExecGraph All wildcard conflict") {
	TestWorld twld;
	const auto e = wld.add();
	wld.add<Position>(e, {1.0f, 0.0f, 0.0f});

	// Wildcard All on Task writes must conflict with a Query reading any component.
	ecs::ExecGraph wildcardGraph(wld);
	const ecs::Entity allId = ecs::All;
	ecs::ExecTaskDesc allTask{};
	allTask.mode = ecs::ExecTaskMode::Serial;
	allTask.execType = ecs::QueryExecType::Parallel;
	allTask.writes = std::span<const ecs::Entity>(&allId, 1);
	allTask.structural = true;
	allTask.invokeFn = [](void*, ecs::WorkerExecCtx*) {};
	auto qReadPos = wld.query().all<Position>();
	CHECK(wildcardGraph.add_task(allTask).valid());
	CHECK(wildcardGraph.add_query(qReadPos, [](const Position&) {}, ecs::QueryExecType::Parallel).valid());
	CHECK(wildcardGraph.compile() == ecs::ExecGraph::Result::Completed);
	CHECK(wildcardGraph.phase_cnt() >= 2U);
}

TEST_CASE("ECS - ExecGraph per-range mutable query callback") {
	TestWorld twld;
	GAIA_FOR(2048) {
		const auto e = wld.add();
		wld.add<Position>(e, {1.0f, 0.0f, 0.0f});
	}

	auto q = wld.query().all<Position&>();
	std::atomic_uint32_t totalVisited{0};
	uint32_t localScratch = 0;

	ecs::ExecGraph graph(wld);
	const auto h = graph.add_query(
			q,
			[localScratch, &totalVisited](ecs::Iter& it) mutable {
				auto pv = it.view_mut<Position>();
				GAIA_EACH(it) {
					++localScratch;
					pv[i].y = (float)localScratch;
					totalVisited.fetch_add(1, std::memory_order_relaxed);
				}
			},
			ecs::QueryExecType::Parallel);
	CHECK(h.valid());
	CHECK(graph.compile() == ecs::ExecGraph::Result::Completed);
	CHECK(graph.run() == ecs::ExecGraph::Result::Completed);
	CHECK(totalVisited.load() == 2048U);
	// Outer localScratch must remain untouched because each range ran on its own copy.
	CHECK(localScratch == 0U);
}

TEST_CASE("ExecScope - commit defers drains while world is locked") {
	TestWorld twld;
	(void)wld.add<Acceleration>();
	(void)wld.add<Rotation>();
	const auto e = wld.add();
	wld.add<Position>(e, {1.0f, 0.0f, 0.0f});

	ecs::ExecPool poolA(wld, 1);
	ecs::ExecPool poolB(wld, 1);
	auto qOuter = wld.query().all<Position>();
	auto qWork = wld.query().all<Position>();
	wld.sync_queries();
	ecs::QueryWork work;

	qOuter.each([&](ecs::Iter&) {
		{
			ecs::ExecScopeDesc descA{};
			descA.pPool = &poolA;
			descA.syncQueries = false;
			ecs::ExecScope scopeA(wld, descA);
			CHECK(work.prepare(qWork) == ecs::QueryJobStatus::Ready);
			auto& w0 = poolA.worker(0);
			work.run_range({0, work.batch_cnt()}, w0, [&](ecs::Iter& it) {
				w0.cmd_buffer().add<Acceleration>(it.view<ecs::Entity>()[0], {5.0f, 6.0f, 7.0f});
			});
			CHECK(scopeA.commit());
		}
		{
			ecs::ExecScopeDesc descB{};
			descB.pPool = &poolB;
			descB.syncQueries = false;
			ecs::ExecScope scopeB(wld, descB);
			CHECK(work.prepare(qWork) == ecs::QueryJobStatus::Ready);
			auto& w0 = poolB.worker(0);
			work.run_range({0, work.batch_cnt()}, w0, [&](ecs::Iter& it) {
				w0.cmd_buffer().add<Rotation>(it.view<ecs::Entity>()[0], {1.0f, 2.0f, 3.0f, 4.0f});
			});
			CHECK(scopeB.commit());
		}
		CHECK_FALSE(wld.has<Acceleration>(e));
		CHECK_FALSE(wld.has<Rotation>(e));
	});

	CHECK(wld.has<Acceleration>(e));
	CHECK(wld.has<Rotation>(e));
	CHECK(wld.get<Acceleration>(e).x == 5.0f);
	CHECK(wld.get<Rotation>(e).w == 4.0f);
}

TEST_CASE("Multithreading - set_max_workers priority split") {
	auto& tp = mt::ThreadPool::get();
	tp.set_max_workers(4, 2);
	CHECK(tp.workers() == 3);

	std::atomic_uint32_t highRuns{0};
	std::atomic_uint32_t lowRuns{0};
	mt::Job hiJob{};
	hiJob.priority = mt::JobPriority::High;
	hiJob.func = [&]() {
		highRuns.fetch_add(1, std::memory_order_relaxed);
	};
	mt::Job loJob{};
	loJob.priority = mt::JobPriority::Low;
	loJob.func = [&]() {
		lowRuns.fetch_add(1, std::memory_order_relaxed);
	};

	const auto h1 = tp.add(GAIA_MOV(hiJob));
	const auto h2 = tp.add(GAIA_MOV(loJob));
	tp.submit(h1);
	tp.submit(h2);
	tp.wait(h1);
	tp.wait(h2);
	CHECK(highRuns.load() == 1);
	CHECK(lowRuns.load() == 1);
}

TEST_CASE("Multithreading - default scheduler startGate orders fan-in parallel dependencies via submit and submit_n") {
	auto sched = ecs::sched_def();

	auto run_case = [&](bool useBatchSubmit) {
		constexpr uint32_t PredGroups = 4U;
		constexpr uint32_t Items = 16U;

		struct GateCtx {
			std::atomic_uint32_t predDone{0};
			std::atomic_uint32_t succDone{0};
			std::atomic_uint32_t violations{0};
			uint32_t expectedPredDone = 0;
		};

		GateCtx ctx{};
		ctx.expectedPredDone = PredGroups * Items;

		auto predWork = [](void* pRaw, uint32_t from, uint32_t to) {
			auto& c = *static_cast<GateCtx*>(pRaw);
			c.predDone.fetch_add(to - from, std::memory_order_release);
		};
		auto succWork = [](void* pRaw, uint32_t from, uint32_t to) {
			auto& c = *static_cast<GateCtx*>(pRaw);
			if (c.predDone.load(std::memory_order_acquire) != c.expectedPredDone)
				c.violations.fetch_add(1U, std::memory_order_relaxed);
			c.succDone.fetch_add(to - from, std::memory_order_relaxed);
		};

		ecs::SchedToken preds[PredGroups]{};
		GAIA_FOR(PredGroups) {
			ecs::SchedParDesc desc{};
			desc.pCtx = &ctx;
			desc.invoke = predWork;
			desc.itemCount = Items;
			desc.groupSize = 1;
			desc.execType = ecs::QueryExecType::ParallelPerf;
			preds[i] = sched.add_par(sched.pCtx, &desc);
		}

		ecs::SchedParDesc succDesc{};
		succDesc.pCtx = &ctx;
		succDesc.invoke = succWork;
		succDesc.itemCount = Items;
		succDesc.groupSize = 1;
		succDesc.execType = ecs::QueryExecType::ParallelPerf;
		const auto succ = sched.add_par(sched.pCtx, &succDesc);

		GAIA_FOR(PredGroups) {
			sched.dep(sched.pCtx, preds[i], succ);
		}

		if (useBatchSubmit) {
			ecs::SchedToken all[PredGroups + 1]{};
			GAIA_FOR(PredGroups) {
				all[i] = preds[i];
			}
			all[PredGroups] = succ;
			sched.submit_n(sched.pCtx, all, PredGroups + 1);
		} else {
			GAIA_FOR(PredGroups) {
				sched.submit(sched.pCtx, preds[i]);
			}
			sched.submit(sched.pCtx, succ);
		}

		sched.wait(sched.pCtx, succ);
		GAIA_FOR(PredGroups) {
			sched.wait(sched.pCtx, preds[i]);
			sched.del(sched.pCtx, preds[i]);
		}
		sched.del(sched.pCtx, succ);

		CHECK(ctx.predDone.load() == PredGroups * Items);
		CHECK(ctx.succDone.load() == Items);
		CHECK(ctx.violations.load() == 0U);
	};

	run_case(false);
	run_case(true);
}

TEST_CASE("ExecGraph - O(1) edge deduplication upgrades payload to visibility and resets cleanly on clear") {
	TestWorld twld;
	ecs::ExecGraph g(wld);

	cnt::darr<uint32_t> order;
	auto make_task = [&](uint32_t id) {
		ecs::ExecTaskDesc desc{};
		desc.pCtx = &order;
		desc.invokeFn = [](void* pRaw, ecs::WorkerExecCtx*) {
			(void)pRaw;
		};
		(void)id;
		return g.add_task(desc);
	};

	const auto a = make_task(0);
	const auto b = make_task(1);
	const auto c = make_task(2);

	// Duplicate payload edge is deduplicated and upgraded to visibility on subsequent dep().
	CHECK(g.dep_payload({a, b}));
	CHECK(g.dep_payload({a, b}));
	CHECK(g.compile() == ecs::ExecGraph::Result::Completed);
	const auto phasesPayload = g.phase_cnt();
	CHECK(phasesPayload == 1U);

	CHECK(g.dep({a, b, true}));
	CHECK(g.dep({a, b, false}));
	CHECK(g.compile() == ecs::ExecGraph::Result::Completed);
	CHECK(g.phase_cnt() == 2U);

	// Gap in raw phases (a -> b visibility, c in same group, plus barrier) compacts cleanly.
	CHECK(g.barrier());
	const auto d = make_task(3);
	CHECK(g.dep({b, c, true}));
	CHECK(g.compile() == ecs::ExecGraph::Result::Completed);
	CHECK(g.phase_cnt() == 4U);
	(void)d;

	// Clearing resets m_edgeIndex so the same handle indices can be wired with fresh semantics.
	g.clear();
	const auto a2 = make_task(10);
	const auto b2 = make_task(11);
	CHECK(g.dep_payload({a2, b2}));
	CHECK(g.compile() == ecs::ExecGraph::Result::Completed);
	CHECK(g.phase_cnt() == 1U);
}

TEST_CASE("QueryJobBatch - caches plan across runs, invalidates on query mutation, and batches submit_n/wait_n") {
	TestWorld twld;
	const auto e = wld.add();
	wld.add<Position>(e, {1.0f, 2.0f, 3.0f});
	wld.add<Scale>(e, {4.0f, 5.0f, 6.0f});

	auto qA = wld.query().all<Position>();
	auto qB = wld.query().all<Scale>();

	std::atomic_uint32_t hitsA{0};
	std::atomic_uint32_t hitsB{0};

	ecs::QueryJobBatch batch(wld);
	const auto hA = batch.add(
			qA,
			[&](ecs::Iter& it) {
				hitsA.fetch_add(it.size(), std::memory_order_relaxed);
			},
			ecs::QueryExecType::Parallel);
	const auto hB = batch.add(
			qB,
			[&](ecs::Iter& it) {
				hitsB.fetch_add(it.size(), std::memory_order_relaxed);
			},
			ecs::QueryExecType::Parallel);

	// Duplicate payload edge is deduplicated and upgraded cleanly.
	CHECK(batch.dep_payload(hA, hB));
	CHECK(batch.dep_payload(hA, hB));

	// The first run builds the plan, and the second run hits the cached plan.
	CHECK(batch.run() == ecs::QueryJobBatch::Result::Completed);
	CHECK(batch.run() == ecs::QueryJobBatch::Result::Completed);
	CHECK(hitsA.load() == 2U);
	CHECK(hitsB.load() == 2U);

	// Mutating a registered query bumps sched_version() and triggers plan rebuild.
	const auto verBefore = qB.sched_version();
	qB.main_thread(true);
	CHECK(qB.sched_version() != verBefore);
	CHECK(batch.run() == ecs::QueryJobBatch::Result::Completed);
	CHECK(hitsA.load() == 3U);
	CHECK(hitsB.load() == 3U);

	// Swapping to an incomplete scheduler still diagnoses UnsupportedScheduler on cached plan.
	qB.main_thread(false);
	CHECK(batch.run() == ecs::QueryJobBatch::Result::Completed);
	ecs::Sched broken{};
	broken.submit = ecs::sched_def().submit;
	broken.wait = ecs::sched_def().wait;
	broken.del = ecs::sched_def().del;
	wld.set_sched(broken);
	CHECK(batch.run() == ecs::QueryJobBatch::Result::UnsupportedScheduler);
	wld.set_sched(ecs::sched_def());
}

TEST_CASE("Sched - sched_submit_n and sched_wait_n respect custom submit/wait wrappers") {
	struct WrapperProbe {
		ecs::Sched base = ecs::sched_def();
		uint32_t submits = 0;
		uint32_t waits = 0;
		uint32_t batchSubmits = 0;
		uint32_t batchWaits = 0;
	};

	auto run_noop = [](void*) {};

	// 1. Wrapper copying sched_def() and overriding only submit/wait must invoke those overrides.
	{
		WrapperProbe probe{};
		ecs::Sched wrapped = probe.base;
		wrapped.pCtx = &probe;
		wrapped.submit = [](void* p, ecs::SchedToken t) {
			auto& pr = *static_cast<WrapperProbe*>(p);
			++pr.submits;
			pr.base.submit(pr.base.pCtx, t);
		};
		wrapped.wait = [](void* p, ecs::SchedToken t) {
			auto& pr = *static_cast<WrapperProbe*>(p);
			++pr.waits;
			pr.base.wait(pr.base.pCtx, t);
		};

		ecs::SchedTaskDesc desc{};
		desc.invoke = run_noop;
		ecs::SchedToken tokens[2] = {
				wrapped.add(wrapped.pCtx, &desc),
				wrapped.add(wrapped.pCtx, &desc),
		};
		ecs::sched_submit_n(wrapped, tokens, 2U);
		ecs::sched_wait_n(wrapped, tokens, 2U);
		GAIA_FOR(2U) ecs::sched_del(wrapped, tokens[i]);
		CHECK(probe.submits == 2U);
		CHECK(probe.waits == 2U);
	}

	// 2. Wrapper providing custom submit_n/wait_n dispatches through the custom batch hooks.
	{
		WrapperProbe probe{};
		ecs::Sched wrapped = probe.base;
		wrapped.pCtx = &probe;
		wrapped.submit = [](void* p, ecs::SchedToken t) {
			auto& pr = *static_cast<WrapperProbe*>(p);
			++pr.submits;
			pr.base.submit(pr.base.pCtx, t);
		};
		wrapped.wait = [](void* p, ecs::SchedToken t) {
			auto& pr = *static_cast<WrapperProbe*>(p);
			++pr.waits;
			pr.base.wait(pr.base.pCtx, t);
		};
		wrapped.submit_n = [](void* p, const ecs::SchedToken* pTokens, uint32_t count) {
			auto& pr = *static_cast<WrapperProbe*>(p);
			++pr.batchSubmits;
			pr.base.submit_n(pr.base.pCtx, pTokens, count);
		};
		wrapped.wait_n = [](void* p, const ecs::SchedToken* pTokens, uint32_t count) {
			auto& pr = *static_cast<WrapperProbe*>(p);
			++pr.batchWaits;
			pr.base.wait_n(pr.base.pCtx, pTokens, count);
		};

		ecs::SchedTaskDesc desc{};
		desc.invoke = run_noop;
		ecs::SchedToken tokens[2] = {
				wrapped.add(wrapped.pCtx, &desc),
				wrapped.add(wrapped.pCtx, &desc),
		};
		ecs::sched_submit_n(wrapped, tokens, 2U);
		ecs::sched_wait_n(wrapped, tokens, 2U);
		GAIA_FOR(2U) ecs::sched_del(wrapped, tokens[i]);
		CHECK(probe.batchSubmits == 1U);
		CHECK(probe.batchWaits == 1U);
		CHECK(probe.submits == 0U);
		CHECK(probe.waits == 0U);
	}
}

TEST_CASE("Multithreading - FutexBucket and SemaphoreFast cache-line isolation and CanWait completion") {
	static_assert(alignof(mt::detail::FutexBucket) >= GAIA_CACHELINE_SIZE);
	static_assert(sizeof(mt::detail::FutexBucket) >= GAIA_CACHELINE_SIZE);
	static_assert(alignof(mt::SemaphoreFast) >= GAIA_CACHELINE_SIZE);
	static_assert(sizeof(mt::SemaphoreFast) >= GAIA_CACHELINE_SIZE);

	// Adjacent FutexBuckets occupy distinct cache lines.
	std::atomic_uint32_t futexes[2]{};
	const auto addr0 = reinterpret_cast<uintptr_t>(&mt::detail::FutexBucket::get(&futexes[0]));
	const auto addr1 = reinterpret_cast<uintptr_t>(&mt::detail::FutexBucket::get(&futexes[1]));
	const auto diff = addr0 > addr1 ? addr0 - addr1 : addr1 - addr0;
	CHECK(diff >= GAIA_CACHELINE_SIZE);

	// Jobs marked CanWait still complete and wake ThreadPool::wait() cleanly.
	auto& tp = mt::ThreadPool::get();
	const auto prevWorkers = tp.workers();
	tp.set_max_workers(2, 0);

	std::atomic_uint32_t counter{0};
	mt::Job sync{};
	sync.flags = (mt::JobCreationFlags)((uint8_t)mt::JobCreationFlags::ManualDelete | (uint8_t)mt::JobCreationFlags::CanWait);
	const auto syncHandle = tp.add(GAIA_MOV(sync));

	constexpr uint32_t JobCount = 64U;
	GAIA_FOR(JobCount) {
		mt::Job j{};
		j.flags = mt::JobCreationFlags::CanWait;
		j.func = [&counter]() {
			counter.fetch_add(1U, std::memory_order_relaxed);
		};
		const auto h = tp.add(GAIA_MOV(j));
		tp.dep(h, syncHandle);
		tp.submit(h);
	}
	tp.submit(syncHandle);
	tp.wait(syncHandle);
	tp.del(syncHandle);

	CHECK(counter.load() == JobCount);
	tp.set_max_workers(prevWorkers, prevWorkers);
}

TEST_CASE("Multithreading - JobQueue empty fast-path, wrap-around, and concurrent stealing") {
	// 1. Empty fast-path and wrap-around beyond queue capacity.
	{
		mt::JobQueue<16> q;
		mt::JobHandle out = (mt::JobHandle)mt::JobNull_t{};
		CHECK_FALSE(q.try_pop(out));
		CHECK(q.empty());

		// Push/pop across multiple wrap-arounds of capacity 16.
		for (uint32_t round = 0; round < 5U; ++round) {
			for (uint32_t i = 0; i < 12U; ++i) {
				const auto h = mt::JobHandle(round * 12U + i + 1U, 1U, 0U);
				CHECK(q.try_push(h));
			}
			for (uint32_t i = 12U; i > 0U; --i) {
				CHECK(q.try_pop(out));
				CHECK(out.id() == round * 12U + i);
			}
			CHECK_FALSE(q.try_pop(out));
			CHECK(q.empty());
		}
	}

	// 2. Concurrent owner pop + 3 stealers consume every pushed handle exactly once.
	{
		constexpr uint32_t TotalItems = 2048U;
		mt::JobQueue<256> q;
		std::atomic_uint32_t seen[TotalItems]{};
		GAIA_FOR(TotalItems) seen[i].store(0U, std::memory_order_relaxed);

		std::atomic_bool producerDone{false};
		std::atomic_uint32_t consumed{0U};

		std::thread stealers[3];
		for (auto& th: stealers) {
			th = std::thread([&]() {
				mt::JobHandle h = (mt::JobHandle)mt::JobNull_t{};
				while (!producerDone.load(std::memory_order_acquire) || !q.empty()) {
					if (q.try_steal(h) && h != (mt::JobHandle)mt::JobNull_t{}) {
						seen[h.id() - 1U].fetch_add(1U, std::memory_order_relaxed);
						consumed.fetch_add(1U, std::memory_order_relaxed);
					} else {
						GAIA_YIELD_CPU;
					}
				}
			});
		}

		mt::JobHandle local = (mt::JobHandle)mt::JobNull_t{};
		for (uint32_t i = 1U; i <= TotalItems; ++i) {
			const auto h = mt::JobHandle(i, 1U, 0U);
			while (!q.try_push(h)) {
				if (q.try_pop(local)) {
					seen[local.id() - 1U].fetch_add(1U, std::memory_order_relaxed);
					consumed.fetch_add(1U, std::memory_order_relaxed);
				}
			}
			if ((i & 3U) == 0U && q.try_pop(local)) {
				seen[local.id() - 1U].fetch_add(1U, std::memory_order_relaxed);
				consumed.fetch_add(1U, std::memory_order_relaxed);
			}
		}
		while (q.try_pop(local)) {
			seen[local.id() - 1U].fetch_add(1U, std::memory_order_relaxed);
			consumed.fetch_add(1U, std::memory_order_relaxed);
		}
		producerDone.store(true, std::memory_order_release);

		for (auto& th: stealers)
			th.join();

		CHECK(consumed.load() == TotalItems);
		GAIA_FOR(TotalItems) CHECK(seen[i].load() == 1U);
	}

	// 3. ThreadPool nested fan-out stealing across High and Low worker classes with rotating victims.
	{
		auto& tp = mt::ThreadPool::get();
		const auto prevWorkers = tp.workers();
		tp.set_max_workers(3, 2);

		std::atomic_uint32_t done{0U};
		mt::Job sync{};
		sync.flags = mt::JobCreationFlags::ManualDelete;
		const auto syncHandle = tp.add(GAIA_MOV(sync));

		for (uint32_t p = 0; p < 6U; ++p) {
			mt::Job parent{};
			parent.priority = (p & 1U) == 0U ? mt::JobPriority::High : mt::JobPriority::Low;
			parent.func = [&tp, &done, syncHandle, prio = parent.priority]() {
				mt::JobHandle children[12];
				GAIA_FOR(12U) {
					mt::Job child{};
					child.priority = prio;
					child.func = [&done]() {
						done.fetch_add(1U, std::memory_order_relaxed);
					};
					children[i] = tp.add(GAIA_MOV(child));
					tp.dep(children[i], syncHandle);
				}
				tp.submit(std::span<mt::JobHandle>(children, 12U));
			};
			const auto ph = tp.add(GAIA_MOV(parent));
			tp.dep(ph, syncHandle);
			tp.submit(ph);
		}

		tp.submit(syncHandle);
		tp.wait(syncHandle);
		tp.del(syncHandle);
		CHECK(done.load() == 72U);

		tp.set_max_workers(prevWorkers, prevWorkers);
	}
}
TEST_CASE("Logging - buffered writes and flushes from different threads preserve all lines") {
	static std::atomic_uint32_t lines = 0;
	lines.store(0);
	const auto oldLine = util::detail::g_log_line_func;
	util::log_flush();
	util::set_log_line_func([](util::LogLevel, const char*) {
		lines.fetch_add(1, std::memory_order_relaxed);
	});
	const auto log = [] {
		GAIA_FOR(4096) {
			GAIA_LOG_N("Buffered line %u", i);
			if (i % 7 == 0)
				util::log_flush();
		}
	};
	std::thread writer(log);
	log();
	writer.join();
	util::log_flush();
	util::set_log_line_func(oldLine);
	CHECK(lines.load() == 8192);
}

TEST_CASE("Multithreading - owning parallel callbacks remain live during concurrent scheduling") {
	auto& tp = mt::ThreadPool::get();
	tp.set_max_workers(4, 4);

	constexpr uint32_t Batches = 32;
	constexpr uint32_t Items = 256;
	std::atomic_uint32_t count = 0;
	std::atomic_uint32_t ready = 0;
	auto schedule = [&] {
		ready.fetch_add(1, std::memory_order_relaxed);
		while (ready.load(std::memory_order_relaxed) != 2)
			std::this_thread::yield();
		GAIA_FOR(Batches) {
			mt::JobParallel job;
			job.func = [&count](const mt::JobArgs& args) {
				count.fetch_add(args.idxEnd - args.idxStart, std::memory_order_relaxed);
			};
			tp.wait(tp.sched_par(GAIA_MOV(job), Items, 8));
		}
	};
	std::thread caller(schedule);
	schedule();
	caller.join();
	CHECK(count.load() == 2 * Batches * Items);
}
