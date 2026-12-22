#include "test_common.h"
#include <chrono>
#include <condition_variable>
#include <limits>
#include <mutex>
#include <thread>
#include "test_mt_shared.h"

//------------------------------------------------------------------------------
// Multithreading
//------------------------------------------------------------------------------

struct ConcurrentArenaWorldProbe {
	uint32_t value = 0;
};

struct CrossThreadPagedProbe {};

TEST_CASE("ECS - Independent worlds do not share allocation arenas") {
	constexpr uint32_t WorkerCount = 2;
	constexpr uint32_t EntityCount = 2048;

	std::atomic_uint32_t ready = 0;
	std::atomic_bool start = false;
	cnt::sarray<uint32_t, WorkerCount> counts{};
	cnt::sarray<std::thread, WorkerCount> workers;

	for (uint32_t workerIdx = 0; workerIdx < WorkerCount; ++workerIdx) {
		workers[workerIdx] = std::thread([&, workerIdx] {
			ecs::World world;
			world.add<ConcurrentArenaWorldProbe>();
			ready.fetch_add(1, std::memory_order_release);
			while (!start.load(std::memory_order_acquire))
				std::this_thread::yield();

			for (uint32_t i = 0; i < EntityCount; ++i) {
				const auto entity = world.add();
				world.add<ConcurrentArenaWorldProbe>(entity, {i});
			}
			counts[workerIdx] = world.query().all<ConcurrentArenaWorldProbe>().count();
		});
	}

	while (ready.load(std::memory_order_acquire) != WorkerCount)
		std::this_thread::yield();
	start.store(true, std::memory_order_release);

	for (auto& worker: workers)
		worker.join();

	CHECK(counts[0] == EntityCount);
	CHECK(counts[1] == EntityCount);
}

TEST_CASE("Allocation arenas route cross-thread small-block frees to the owner") {
	using PagedProbeAllocator = mem::PagedAllocator<CrossThreadPagedProbe, 64>;
	std::atomic<void*> smallBlock = nullptr;
	std::atomic<void*> pagedBlock = nullptr;
	std::atomic<void*> chunkBlock = nullptr;
	std::atomic_bool allocated = false;
	std::atomic_bool release = false;

	std::thread worker([&] {
		smallBlock.store(mem::SmallBlockAllocator::get().alloc(64), std::memory_order_release);
		pagedBlock.store(PagedProbeAllocator::get().alloc(0), std::memory_order_release);
#if GAIA_ECS_CHUNK_ALLOCATOR
		chunkBlock.store(ecs::ChunkAllocator::get().alloc(8192), std::memory_order_release);
#endif
		allocated.store(true, std::memory_order_release);
		while (!release.load(std::memory_order_acquire))
			std::this_thread::yield();
		mem::SmallBlockAllocator::get().flush(true);
		PagedProbeAllocator::get().flush();
#if GAIA_ECS_CHUNK_ALLOCATOR
		ecs::ChunkAllocator::get().flush(true);
#endif
	});

	while (!allocated.load(std::memory_order_acquire))
		std::this_thread::yield();
	mem::SmallBlockAllocator::get().free(smallBlock.load(std::memory_order_acquire));
	PagedProbeAllocator::get().free(pagedBlock.load(std::memory_order_acquire));
#if GAIA_ECS_CHUNK_ALLOCATOR
	ecs::ChunkAllocator::get().free(chunkBlock.load(std::memory_order_acquire));
#endif
	release.store(true, std::memory_order_release);
	worker.join();

	auto* localSmallBlock = mem::SmallBlockAllocator::get().alloc(64);
	CHECK(localSmallBlock != nullptr);
	mem::SmallBlockAllocator::get().free(localSmallBlock);
	mem::SmallBlockAllocator::get().flush(true);
	for (const auto& stats: mem::SmallBlockAllocator::get().stats().stats) {
		CHECK(stats.num_pages == 0);
		CHECK(stats.mem_used == 0);
	}
	auto* localPagedBlock = PagedProbeAllocator::get().alloc(0);
	CHECK(localPagedBlock != nullptr);
	PagedProbeAllocator::get().free(localPagedBlock);
	PagedProbeAllocator::get().flush();
}
namespace {
	struct ArenaTestCategory {};

	using TestPagedArena = mem::PagedAllocator<ArenaTestCategory, 64>;

	struct ArenaTestBlocks {
		void* small;
		void* paged;
#if GAIA_ECS_CHUNK_ALLOCATOR
		void* chunk;
#endif
	};

	ArenaTestBlocks alloc_test_blocks() {
		return {
				mem::SmallBlockAllocator::get().alloc(64),
				TestPagedArena::get().alloc(0),
#if GAIA_ECS_CHUNK_ALLOCATOR
				ecs::ChunkAllocator::get().alloc(ecs::MinMemoryBlockSize),
#endif
		};
	}

	void free_test_blocks(ArenaTestBlocks blocks) {
		mem::SmallBlockAllocator::get().free(blocks.small);
		TestPagedArena::get().free(blocks.paged);
#if GAIA_ECS_CHUNK_ALLOCATOR
		ecs::ChunkAllocator::get().free(blocks.chunk);
#endif
	}

	void flush_test_arenas() {
		mem::SmallBlockAllocator::get().flush(true);
		TestPagedArena::get().flush();
#if GAIA_ECS_CHUNK_ALLOCATOR
		ecs::ChunkAllocator::get().flush(true);
#endif
	}

	void wait_for_arena_phase(const std::atomic_uint32_t& phase, uint32_t target) {
		while (phase.load(std::memory_order_acquire) < target)
			std::this_thread::yield();
	}

	struct TestArenaUsage {
		uint32_t pages;
		uint64_t small;
		uint64_t paged;
#if GAIA_ECS_CHUNK_ALLOCATOR
		uint64_t chunk;
#endif
	};

	TestArenaUsage arena_usage() {
		const auto small = mem::SmallBlockAllocator::get().stats().stats[mem::small_block_size_type(64)];
		const auto paged = TestPagedArena::get().stats();
#if GAIA_ECS_CHUNK_ALLOCATOR
		const auto chunk = ecs::ChunkAllocator::get().stats().stats[0];
		return {small.num_pages + paged.num_pages + chunk.num_pages, small.mem_used, paged.mem_used, chunk.mem_used};
#else
		return {small.num_pages + paged.num_pages, small.mem_used, paged.mem_used};
#endif
	}
} // namespace

TEST_CASE("Allocation arenas - short-lived threads release arena objects and pages") {
	const auto before = ArenaTestHooks::live();
	for (uint32_t i = 0; i < 24; ++i)
		std::thread([] { free_test_blocks(alloc_test_blocks()); }).join();
	const auto after = ArenaTestHooks::live();
	CHECK(after.arenas == before.arenas);
	CHECK(after.bytes == before.bytes);
}

TEST_CASE("Allocation arenas - blocks can be freed after the owner exits") {
	const auto before = ArenaTestHooks::live();
	ArenaTestBlocks blocks[2]{};
	std::thread([&] {
		blocks[0] = alloc_test_blocks();
		blocks[1] = alloc_test_blocks();
	}).join();
	const auto orphaned = ArenaTestHooks::live();
	CHECK(orphaned.arenas > before.arenas);
	CHECK(orphaned.bytes > before.bytes);

	std::thread([&] { free_test_blocks(blocks[0]); }).join();
	const auto halfFreed = ArenaTestHooks::live();
	CHECK(halfFreed.arenas == orphaned.arenas);
	CHECK(halfFreed.bytes == orphaned.bytes);

	std::thread([&] { free_test_blocks(blocks[1]); }).join();
	const auto after = ArenaTestHooks::live();
	CHECK(after.arenas == before.arenas);
	CHECK(after.bytes == before.bytes);
}

TEST_CASE("Allocation arenas - flush on the caller reclaims parked worker pages") {
	std::atomic_uint32_t phase{0};
	ArenaTestBlocks blocks[2]{};
	TestArenaUsage full{}, partial{}, empty{};
	std::thread worker([&] {
		blocks[0] = alloc_test_blocks();
		blocks[1] = alloc_test_blocks();
		full = arena_usage();
		phase.store(1, std::memory_order_release);
		wait_for_arena_phase(phase, 2);
		partial = arena_usage();
		phase.store(3, std::memory_order_release);
		wait_for_arena_phase(phase, 4);
		empty = arena_usage();
	});

	wait_for_arena_phase(phase, 1);
	free_test_blocks(blocks[0]);
	flush_test_arenas();
	phase.store(2, std::memory_order_release);
	wait_for_arena_phase(phase, 3);

	free_test_blocks(blocks[1]);
	flush_test_arenas();
	phase.store(4, std::memory_order_release);
	worker.join();

	CHECK(partial.pages == full.pages);
	CHECK(empty.pages == 0);
	CHECK(partial.small > 0);
	CHECK(partial.small * 2 == full.small);
	CHECK(partial.paged > 0);
	CHECK(partial.paged * 2 == full.paged);
	CHECK(empty.small == 0);
	CHECK(empty.paged == 0);
#if GAIA_ECS_CHUNK_ALLOCATOR
	CHECK(partial.chunk > 0);
	CHECK(partial.chunk * 2 == full.chunk);
	CHECK(empty.chunk == 0);
#endif
}

#if GAIA_ECS_CHUNK_ALLOCATOR
TEST_CASE("Allocation arenas - remote drain work stays constant as live pages grow") {
	constexpr uint32_t MaxPages = 24;
	constexpr auto BlocksPerPage = ecs::detail::MemoryPage::NBlocks;

	for (uint32_t pages: {1U, MaxPages}) {
		auto& alloc = ecs::ChunkAllocator::get();
		alloc.flush(true);
		void* held[MaxPages * BlocksPerPage]{};
		const auto count = pages * BlocksPerPage - 1;
		for (uint32_t idx = 0; idx < count; ++idx)
			held[idx] = alloc.alloc(ecs::MinMemoryBlockSize);
		CHECK(alloc.stats().stats[0].num_pages == pages);

		auto visits = ArenaTestHooks::remote_visits();
		auto* extra = alloc.alloc(ecs::MinMemoryBlockSize);
		alloc.free(extra);
		CHECK(ArenaTestHooks::remote_visits() - visits == 0);

		std::thread([&] { ecs::ChunkAllocator::get().free(held[0]); }).join();
		visits = ArenaTestHooks::remote_visits();
		auto* recycled = alloc.alloc(ecs::MinMemoryBlockSize);
		CHECK(ArenaTestHooks::remote_visits() - visits == 1);
		CHECK(recycled == held[0]);
		held[0] = recycled;

		for (uint32_t idx = 0; idx < count; ++idx)
			alloc.free(held[idx]);
		alloc.flush(true);
	}
}
#endif

TEST_CASE("Allocation arenas - concurrent enqueue and retirement keep all releases") {
	constexpr uint32_t Rounds = 12;
	constexpr uint32_t BlocksPerProducer = 32;
	constexpr uint32_t ProducerCount = 3;
	const auto before = ArenaTestHooks::live();

	for (uint32_t round = 0; round < Rounds; ++round) {
		std::atomic_uint32_t phase{0};
		ArenaTestBlocks blocks[ProducerCount][BlocksPerProducer]{};
		std::thread owner([&] {
			for (auto& group: blocks) {
				for (auto& block: group)
					block = alloc_test_blocks();
			}
			phase.store(1, std::memory_order_release);
			wait_for_arena_phase(phase, 2);
			for (uint32_t i = 0; i < BlocksPerProducer; ++i)
				free_test_blocks(alloc_test_blocks());
		});
		std::thread producers[ProducerCount];
		for (uint32_t n = 0; n < ProducerCount; ++n) {
			producers[n] = std::thread([&, n] {
				wait_for_arena_phase(phase, 2);
				for (uint32_t i = 0; i < BlocksPerProducer - 1; ++i)
					free_test_blocks(blocks[n][i]);
				wait_for_arena_phase(phase, 3);
				free_test_blocks(blocks[n][BlocksPerProducer - 1]);
			});
		}

		wait_for_arena_phase(phase, 1);
		phase.store(2, std::memory_order_release);
		flush_test_arenas();
		owner.join();
		phase.store(3, std::memory_order_release);
		for (auto& producer: producers)
			producer.join();
	}

	const auto after = ArenaTestHooks::live();
	CHECK(after.arenas == before.arenas);
	CHECK(after.bytes == before.bytes);
}

TEST_CASE("ECS - Query job batches retain effects until unrelated jobs release protection") {
	TestWorld twld;
	ExternalSchedProbe probe;
	wld.set_sched(probe.sched());
	auto entity = wld.add();
	wld.add<ExternalExecProbeComp>(entity, {1});
	auto query = wld.query().all<ExternalExecProbeComp&>();
	uint32_t notifications = 0;
	wld.observer()
			.event(ecs::ObserverEvent::OnSet)
			.all<ExternalExecProbeComp>()
			.on_each([&](const ExternalExecProbeComp&) {
				++notifications;
			});
	auto unrelatedQuery = wld.query().all<const ExternalExecProbeComp>();
	auto unrelated = unrelatedQuery.job([](const ExternalExecProbeComp&) {}, ecs::QueryExecType::Parallel);
	{
		ecs::QueryJobScope batch(wld);
		auto job = query.job(
				[](ExternalExecProbeComp& value) {
					++value.value;
				},
				ecs::QueryExecType::Parallel);
		CHECK_FALSE(batch.finish());
		job.submit();
		job.wait();
		CHECK(notifications == 0);
		CHECK(batch.finish());
		// A finished batch cannot deliver callbacks while an unrelated job still protects the world.
		CHECK(notifications == 0);
	}
	unrelated.del();
	CHECK(notifications == 1);
}

TEST_CASE("ECS - Query jobs use external scheduler wrappers") {
	TestWorld twld;
	ExternalSchedProbe probe;
	wld.set_sched(probe.sched());

	constexpr uint32_t EntityCount = 29;
	GAIA_FOR(EntityCount) {
		auto e = wld.add();
		wld.add<ExternalExecProbeComp>(e, {1});
	}

	uint32_t hitsA = 0;
	uint32_t hitsB = 0;
	auto queryA = wld.query().all<ExternalExecProbeComp>();
	auto queryB = wld.query().all<ExternalExecProbeComp>();

	auto jobA = queryA.job(
			[&](ecs::Iter& it) {
				hitsA += (uint32_t)it.entity_rows().size();
			},
			ecs::QueryExecType::Default);
	auto jobB = queryB.job(
			[&](ecs::Iter& it) {
				hitsB += (uint32_t)it.entity_rows().size();
			},
			ecs::QueryExecType::Default);

	CHECK(probe.addTaskCalls == 2);
	CHECK(probe.addParallelCalls == 0);
	CHECK(probe.submitCalls == 0);
	CHECK(probe.waitCalls == 0);
	CHECK(probe.delCalls == 0);
	CHECK(hitsA == 0);
	CHECK(hitsB == 0);

	jobA.submit();
	jobB.submit();
	CHECK(probe.submitCalls == 2);
	CHECK(hitsA == EntityCount);
	CHECK(hitsB == EntityCount);

	jobA.wait();
	jobB.wait();
	jobA.del();
	jobB.del();

	CHECK(probe.waitCalls == 2);
	CHECK(probe.delCalls == 2);
}

//! Default jobs snapshot changed-filter membership during coordinator preparation.
TEST_CASE("ECS - Default query jobs snapshot changed filters before execution") {
	TestWorld twld;
	ExternalSchedProbe probe;
	wld.set_sched(probe.sched());

	const auto entity = wld.add();
	wld.add<ExternalExecProbeComp>(entity, {1});
	auto query = wld.query().all<ExternalExecProbeComp>().changed<ExternalExecProbeComp>();
	query.each([](const ExternalExecProbeComp&) {});
	uint32_t hits = 0;
	query.each([&](const ExternalExecProbeComp&) {
		++hits;
	});
	CHECK(hits == 0);

	auto job = query.job(
			[&](const ExternalExecProbeComp& value) {
				CHECK(value.value == 2);
				++hits;
			},
			ecs::QueryExecType::Default);
	CHECK_FALSE(job.valid());
	CHECK(hits == 0);
	// Payload changes after preparation cannot add rows to the prepared set.
	wld.set<ExternalExecProbeComp>(entity) = {2};
	job.submit();
	job.wait();
	CHECK(hits == 0);
	query.each([&](const ExternalExecProbeComp& value) {
		CHECK(value.value == 2);
		++hits;
	});
	CHECK(hits == 1);
}

TEST_CASE("ECS - Prepared jobs reject eager schedulers without consuming changes") {
	TestWorld twld;
	ExternalSchedProbe probe;
	auto entity = wld.add();
	wld.add<ExternalExecProbeComp>(entity, {1});

	auto query = wld.query().all<ExternalExecProbeComp>().changed<ExternalExecProbeComp>();
	query.each([](const ExternalExecProbeComp&) {});
	wld.set<ExternalExecProbeComp>(entity) = {2};

	auto eager = probe.sched();
	eager.sched = eager.add;
	eager.add = nullptr;
	eager.sched_par = eager.add_par;
	eager.add_par = nullptr;
	wld.set_sched(eager);

	ecs::SchedJob job;
	job = query.job([](const ExternalExecProbeComp&) {});
	CHECK_FALSE(job.valid());
	CHECK(probe.addTaskCalls == 0);
	job.del();
	job = query.job([](const ExternalExecProbeComp&) {}, ecs::QueryExecType::Parallel);
	CHECK_FALSE(job.valid());
	CHECK(probe.addParallelCalls == 0);
	job.del();
	for (uint32_t missing = 0; missing < 3; ++missing) {
		auto incomplete = probe.sched();
		if (missing == 0)
			incomplete.submit = nullptr;
		if (missing == 1)
			incomplete.wait = nullptr;
		if (missing == 2)
			incomplete.del = nullptr;
		wld.set_sched(incomplete);
		job = query.job([](const ExternalExecProbeComp&) {});
		CHECK_FALSE(job.valid());
		job = query.job([](const ExternalExecProbeComp&) {}, ecs::QueryExecType::Parallel);
		CHECK_FALSE(job.valid());
	}

	wld.set_sched(probe.sched());
	uint32_t hits = 0;
	job = query.job([&](const ExternalExecProbeComp&) {
		++hits;
	});

	CHECK(job.valid());
	if (!job.valid())
		return;

	job.submit();
	job.wait();
	CHECK(hits == 1);
}

TEST_CASE("ECS - Query jobs snapshot filters and support grouped sparse and seeded plans") {
	TestWorld twld;
	ExternalSchedProbe probe;
	wld.set_sched(probe.sched());
	const auto entity = wld.add();
	wld.add<ExternalExecProbeComp>(entity, {1});

	auto query = wld.query().all<ExternalExecProbeComp>();
	uint32_t hits = 0;
	ecs::SchedJob job;
	job = query.job([&](const ExternalExecProbeComp& value) {
		CHECK(value.value == 1);
		++hits;
	});

	CHECK(job.valid());
	CHECK(hits == 0);
	job.submit();
	job.wait();
	CHECK(hits == 1);
	job.del();
	auto filtered = wld.query().all<ExternalExecProbeComp>().changed<ExternalExecProbeComp>();
	filtered.each([](const ExternalExecProbeComp&) {});
	job = filtered.job([&](ecs::Iter&) {
		++hits;
	});

	CHECK_FALSE(job.valid());
	wld.set<ExternalExecProbeComp>(entity) = {2};
	CHECK(hits == 1);
	auto grouped = wld.query().all<ExternalExecProbeComp>().group_by(ecs::ChildOf);
	job = grouped.job([&](ecs::Iter& it) {
		hits += it.size();
	});

	CHECK(job.valid());
	job.submit();
	job.wait();
	CHECK(hits == 2);
	job.del();
	grouped.group_id(entity);
	job = grouped.job([](ecs::Iter&) {});
	CHECK_FALSE(job.valid());
	auto sparseEntity = wld.add();
	wld.add<PositionSparse>(sparseEntity, {1, 2, 3});
	auto seeded = wld.query().is(sparseEntity);
	uint32_t seededHits = 0;
	job = seeded.job([&](ecs::Iter& it) {
		seededHits += it.size();
	});

	CHECK(job.valid());
	job.submit();
	job.wait();
	CHECK(seededHits == 1);
	job.del();
	auto sparse = wld.query().all<PositionSparse>();
	uint32_t sparseHits = 0;

	job = sparse.job([&](const PositionSparse& value) {
		CHECK(value.x == 1);
		CHECK(value.y == 2);
		CHECK(value.z == 3);
		++sparseHits;
	});

	CHECK(job.valid());
	job.submit();
	job.wait();
	CHECK(sparseHits == 1);
}

TEST_CASE("ECS - Prepared query jobs preserve sorted ranges and execution modes") {
	TestWorld twld;
	GAIA_FOR(12) {
		auto entity = wld.add();
		wld.add<Position>(entity, {float(12 - i), 0, 0});
		if (i == 0)
			wld.enable(entity, false);
	}

	const auto sortPos = [](const ecs::World&, const void* a, const void* b) {
		return (((const Position*)a)->x > ((const Position*)b)->x) ? 1 : -1;
	};

	auto query = wld.query().all<Position>().sort_by<Position>(sortPos);
	const ecs::QueryExecType modes[] = {
			ecs::QueryExecType::Default, ecs::QueryExecType::Parallel, ecs::QueryExecType::ParallelPerf,
			ecs::QueryExecType::ParallelEff};

	for (auto mode: modes) {
		ExternalSchedProbe probe;
		wld.set_sched(probe.sched());
		uint32_t hits = 0;
		float last = 0;
		ecs::SchedJob job;
		job = query.job(
				[&](const Position& value) {
					CHECK(value.x > last);
					last = value.x;
					++hits;
				},
				mode);
		CHECK(job.valid());
		if (!job.valid())
			return;
		job.submit();
		job.wait();
		CHECK(hits == 11);
	}
}

TEST_CASE("ECS - Parallel query jobs add scheduler work without running it") {
	TestWorld twld;
	ExternalSchedProbe probe;
	wld.set_sched(probe.sched());

	constexpr uint32_t EntityCount = 31;
	GAIA_FOR(EntityCount) {
		auto e = wld.add();
		wld.add<ExternalExecProbeComp>(e, {1});
	}

	uint32_t hitsA = 0;
	uint32_t hitsB = 0;
	auto queryA = wld.query().all<ExternalExecProbeComp>();
	auto queryB = wld.query().all<ExternalExecProbeComp>();

	auto jobA = queryA.job(
			[&](ecs::Iter& it) {
				hitsA += (uint32_t)it.entity_rows().size();
			},
			ecs::QueryExecType::Parallel);
	auto jobB = queryB.job(
			[&](ecs::Iter& it) {
				hitsB += (uint32_t)it.entity_rows().size();
			},
			ecs::QueryExecType::Parallel);

	CHECK(probe.addTaskCalls == 0);
	CHECK(probe.addParallelCalls == 2);
	CHECK(probe.submitCalls == 0);
	CHECK(probe.waitCalls == 0);
	CHECK(probe.delCalls == 0);
	CHECK(hitsA == 0);
	CHECK(hitsB == 0);

	jobB.dep(jobA);
	CHECK(probe.depCalls == 1);

	jobA.submit();
	jobB.submit();
	CHECK(probe.submitCalls == 2);
	CHECK(hitsA == EntityCount);
	CHECK(hitsB == EntityCount);

	jobA.wait();
	jobB.wait();
	jobA.del();
	jobB.del();

	CHECK(probe.waitCalls == 2);
	CHECK(probe.delCalls == 2);
}

TEST_CASE("ECS - Grouped parallel query jobs expose prepared scheduler ranges") {
	TestWorld twld;
	ExternalSchedProbe probe;
	wld.set_sched(probe.sched());

	const auto groupRel = wld.add();
	const auto selectedGroup = wld.add();
	const auto otherGroup = wld.add();

	constexpr uint32_t SelectedCount = 7;
	constexpr uint32_t OtherCount = 5;
	GAIA_FOR(SelectedCount) {
		auto e = wld.add();
		wld.add<ExternalExecProbeComp>(e, {1});
		wld.add(e, ecs::Pair(groupRel, selectedGroup));
	}
	GAIA_FOR(OtherCount) {
		auto e = wld.add();
		wld.add<ExternalExecProbeComp>(e, {1});
		wld.add(e, ecs::Pair(groupRel, otherGroup));
	}

	uint32_t hits = 0;
	auto query = wld.query().all<ExternalExecProbeComp>().group_by(groupRel);
	query.group_id(selectedGroup);
	auto job = query.job(
			[&](ecs::Iter& it) {
				hits += (uint32_t)it.entity_rows().size();
			},
			ecs::QueryExecType::Parallel);

	CHECK(probe.addTaskCalls == 0);
	CHECK(probe.addParallelCalls == 1);
	CHECK(probe.submitCalls == 0);
	CHECK(hits == 0);

	job.submit();
	CHECK(probe.submitCalls == 1);
	CHECK(probe.invokeCalls >= 1);
	CHECK(hits == SelectedCount);

	job.wait();
	job.del();
	CHECK(probe.waitCalls >= 1);
	CHECK(probe.delCalls >= 1);
}

TEST_CASE("ECS - Typed query jobs add scheduler parallel work without blocking internally") {
	TestWorld twld;
	ExternalSchedProbe probe;
	wld.set_sched(probe.sched());

	constexpr uint32_t EntityCount = 27;
	GAIA_FOR(EntityCount) {
		auto e = wld.add();
		wld.add<ExternalExecProbeComp>(e, {1});
	}

	uint32_t hits = 0;
	auto query = wld.query().all<ExternalExecProbeComp&>();
	auto job = query.job(
			[&](ExternalExecProbeComp& comp) {
				++hits;
				++comp.value;
			},
			ecs::QueryExecType::Parallel);

	CHECK(probe.addTaskCalls == 0);
	CHECK(probe.addParallelCalls == 1);
	CHECK(probe.runParallelCalls == 0);
	CHECK(probe.submitCalls == 0);
	CHECK(hits == 0);

	job.submit();
	CHECK(probe.submitCalls == 1);
	CHECK(probe.invokeCalls >= 1);
	CHECK(hits == EntityCount);

	job.wait();
	uint32_t mutated = 0;
	wld.query().all<const ExternalExecProbeComp>().each([&](const ExternalExecProbeComp& comp) {
		CHECK(comp.value == 2);
		++mutated;
	});
	CHECK(mutated == EntityCount);

	job.del();
	CHECK(probe.waitCalls == 1);
	CHECK(probe.delCalls == 1);
}

TEST_CASE("ECS - System jobs use external scheduler wrappers") {
	TestWorld twld;
	ExternalSchedProbe probe;
	wld.set_sched(probe.sched());

	constexpr uint32_t EntityCount = 23;
	GAIA_FOR(EntityCount) {
		auto e = wld.add();
		wld.add<ExternalExecProbeComp>(e, {1});
	}

	uint32_t hits = 0;
	auto sys = wld.system().all<ExternalExecProbeComp>().mode(ecs::QueryExecType::Parallel).on_each([&](ecs::Iter& it) {
		hits += (uint32_t)it.entity_rows().size();
	});

	auto job = sys.job();
	CHECK(probe.addTaskCalls == 0);
	CHECK(probe.addParallelCalls == 1);
	CHECK(probe.submitCalls == 0);
	CHECK(hits == 0);

	job.submit();
	CHECK(probe.submitCalls == 1);
	CHECK(hits == EntityCount);

	job.wait();
	job.del();
	CHECK(probe.waitCalls == 1);
	CHECK(probe.delCalls == 1);
}

TEST_CASE("ECS - Scheduler descriptors preserve background flags for external schedulers") {
	ExternalSchedProbe probe;
	const auto sched = probe.sched();

	std::atomic_bool taskRan = false;
	ecs::SchedTaskDesc taskDesc{};
	taskDesc.pCtx = &taskRan;
	taskDesc.invoke = [](void* pCtx) {
		((std::atomic_bool*)pCtx)->store(true, std::memory_order_release);
	};
	taskDesc.execType = ecs::QueryExecType::Default;
	taskDesc.flags = ecs::SchedFlags::Background;

	auto taskJob = ecs::sched_add(sched, taskDesc, nullptr, nullptr);
	CHECK(taskJob.valid());
	CHECK(probe.addTaskCalls == 1);
	CHECK(probe.addedTasks[0].flags == ecs::SchedFlags::Background);
	CHECK(ecs::sched_flags_has(probe.addedTasks[0].flags, ecs::SchedFlags::Background));
	CHECK_FALSE(taskRan.load(std::memory_order_acquire));

	taskJob.submit();
	CHECK(taskRan.load(std::memory_order_acquire));
	taskJob.wait();
	taskJob.del();

	std::atomic_uint32_t items = 0;
	ecs::SchedParDesc parDesc{};
	parDesc.pCtx = &items;
	parDesc.invoke = [](void* pCtx, uint32_t idxStart, uint32_t idxEnd) {
		((std::atomic_uint32_t*)pCtx)->fetch_add(idxEnd - idxStart, std::memory_order_release);
	};
	parDesc.itemCount = 4;
	parDesc.groupSize = 2;
	parDesc.execType = ecs::QueryExecType::Parallel;
	parDesc.flags = ecs::SchedFlags::Background;

	auto parJob = ecs::sched_add_par(sched, parDesc, nullptr, nullptr);
	CHECK(parJob.valid());
	CHECK(probe.addParallelCalls == 1);
	CHECK(probe.addedParallel[0].flags == ecs::SchedFlags::Background);
	CHECK(ecs::sched_flags_has(probe.addedParallel[0].flags, ecs::SchedFlags::Background));
	CHECK(items.load(std::memory_order_acquire) == 0);

	parJob.submit();
	CHECK(items.load(std::memory_order_acquire) == parDesc.itemCount);
	parJob.wait();
	parJob.del();

	CHECK(probe.submitCalls == 2);
	CHECK(probe.waitCalls == 2);
	CHECK(probe.delCalls == 2);
}

TEST_CASE("ECS - Default scheduler routes background flags outside frame update") {
	auto& tp = mt::ThreadPool::get();
	tp.set_max_workers(2, 2);
	tp.set_background_workers(1);

	struct BackgroundSchedCtx {
		std::atomic_bool release = false;
		std::atomic_bool blockingStarted = false;
		std::atomic_bool blockingDone = false;
		std::atomic_bool blockingCtxOk = false;
		std::atomic_bool queuedRan = false;
		std::atomic_bool queuedCtxOk = false;
	};

	BackgroundSchedCtx ctx;
	ecs::SchedTaskDesc blockingDesc{};
	blockingDesc.pCtx = &ctx;
	blockingDesc.invoke = [](void* pCtx) {
		auto& ctx = *(BackgroundSchedCtx*)pCtx;
		auto* workerCtx = mt::detail::tl_workerCtx;
		ctx.blockingCtxOk.store(workerCtx != nullptr && workerCtx->background, std::memory_order_release);
		ctx.blockingStarted.store(true, std::memory_order_release);
		while (!ctx.release.load(std::memory_order_acquire))
			std::this_thread::yield();
		ctx.blockingDone.store(true, std::memory_order_release);
	};
	blockingDesc.flags = ecs::SchedFlags::Background;

	auto blockingJob = ecs::sched_add(ecs::Sched{}, blockingDesc, nullptr, nullptr);
	blockingJob.submit();

	const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
	while (!ctx.blockingStarted.load(std::memory_order_acquire) && std::chrono::steady_clock::now() < deadline)
		std::this_thread::yield();

	CHECK(ctx.blockingStarted.load(std::memory_order_acquire));
	CHECK(ctx.blockingCtxOk.load(std::memory_order_acquire));

	ecs::SchedTaskDesc queuedDesc{};
	queuedDesc.pCtx = &ctx;
	queuedDesc.invoke = [](void* pCtx) {
		auto& ctx = *(BackgroundSchedCtx*)pCtx;
		auto* workerCtx = mt::detail::tl_workerCtx;
		ctx.queuedCtxOk.store(workerCtx != nullptr && workerCtx->background, std::memory_order_release);
		ctx.queuedRan.store(true, std::memory_order_release);
	};
	queuedDesc.flags = ecs::SchedFlags::Background;

	auto queuedJob = ecs::sched_add(ecs::Sched{}, queuedDesc, nullptr, nullptr);
	queuedJob.submit();

	std::atomic_bool frameRan = false;
	mt::Job frameJob;
	frameJob.flags = mt::JobCreationFlags::ManualDelete;
	frameJob.func = [&]() {
		frameRan.store(true, std::memory_order_release);
	};

	const auto frameHandle = tp.sched(GAIA_MOV(frameJob));
	tp.wait(frameHandle);
	tp.del(frameHandle);

	GAIA_FOR(64) {
		tp.update();
		std::this_thread::yield();
	}

	CHECK(frameRan.load(std::memory_order_acquire));
	CHECK_FALSE(ctx.blockingDone.load(std::memory_order_acquire));
	CHECK_FALSE(ctx.queuedRan.load(std::memory_order_acquire));

	ctx.release.store(true, std::memory_order_release);
	blockingJob.wait();
	queuedJob.wait();

	CHECK(ctx.blockingDone.load(std::memory_order_acquire));
	CHECK(ctx.queuedRan.load(std::memory_order_acquire));
	CHECK(ctx.queuedCtxOk.load(std::memory_order_acquire));

	blockingJob.del();
	queuedJob.del();
	tp.set_background_workers(0);
}

TEST_CASE("Multithreading - JobHandle") {
	const mt::JobHandle defaultHandle;
	CHECK(defaultHandle.id() == mt::JobHandle::IdMask);
	CHECK(defaultHandle.gen() == mt::JobHandle::GenMask);
	CHECK(defaultHandle.prio() == mt::JobHandle::PrioMask);
	CHECK(defaultHandle == mt::JobNull);
	CHECK_FALSE(defaultHandle != mt::JobNull);

	const mt::JobHandle handle(123, 45, 1);
	CHECK(handle.id() == 123);
	CHECK(handle.gen() == 45);
	CHECK(handle.prio() == 1);
	CHECK(handle != defaultHandle);
	CHECK(handle != mt::JobNull);
	CHECK_FALSE(handle == mt::JobNull);

	const mt::JobHandle handleFromValue((uint32_t)handle.value());
	CHECK(handleFromValue == handle);
	CHECK(handleFromValue.value() == handle.value());
}

TEST_CASE("Multithreading - Event") {
	mt::Event event;
	CHECK_FALSE(event.is_set());

	event.set();
	CHECK(event.is_set());
	event.wait();
	CHECK_FALSE(event.is_set());

	std::atomic<bool> waiterStarted = false;
	std::atomic<bool> waiterFinished = false;

	std::thread waiter([&]() {
		waiterStarted.store(true, std::memory_order_release);
		event.wait();
		waiterFinished.store(true, std::memory_order_release);
	});

	while (!waiterStarted.load(std::memory_order_acquire)) {
	}
	CHECK_FALSE(waiterFinished.load(std::memory_order_acquire));

	event.set();
	waiter.join();
	CHECK(waiterFinished.load(std::memory_order_acquire));

	event.reset();
	CHECK_FALSE(event.is_set());
}

TEST_CASE("Multithreading - ScheduleParallelRef") {
	auto& tp = mt::ThreadPool::get();
	CHECK(mt::ThreadPool::hw_thread_cnt() >= 1);
	CHECK(mt::ThreadPool::hw_efficiency_cores_cnt() <= mt::ThreadPool::hw_thread_cnt());

	JobParallelRefProbe ctx;
	mt::JobParallelRef jobRef{&ctx, &JobParallelRefProbe::invoke, mt::JobPriority::High};

	tp.set_max_workers(0, 0);
	CHECK(tp.workers() == 0);

	auto handle = tp.sched_par(jobRef, 7, 16);
	tp.wait(handle);
	CHECK(ctx.items.load(std::memory_order_relaxed) == 7);
	CHECK(ctx.batches.load(std::memory_order_relaxed) == 1);

	ctx.items.store(0, std::memory_order_relaxed);
	ctx.batches.store(0, std::memory_order_relaxed);

	handle = tp.sched_par(jobRef, 25, 4);
	tp.wait(handle);
	CHECK(ctx.items.load(std::memory_order_relaxed) == 25);
	CHECK(ctx.batches.load(std::memory_order_relaxed) > 1);

	tp.set_max_workers(2, 2);
	CHECK(tp.workers() == 1);

	ctx.items.store(0, std::memory_order_relaxed);
	ctx.batches.store(0, std::memory_order_relaxed);

	handle = tp.sched_par(jobRef, 32, 0);
	tp.wait(handle);
	CHECK(ctx.items.load(std::memory_order_relaxed) == 32);
	CHECK(ctx.batches.load(std::memory_order_relaxed) >= 1);
}

TEST_CASE("Multithreading - ScheduleParallel handles full uint32 range") {
	auto& tp = mt::ThreadPool::get();
	tp.set_max_workers(0, 0);

	std::atomic_uint32_t calls = 0;
	std::atomic_uint32_t begin = 0;
	std::atomic_uint32_t end = 0;
	mt::JobParallel job;
	job.func = [&](const mt::JobArgs& args) {
		calls.fetch_add(1, std::memory_order_relaxed);
		begin.store(args.idxStart, std::memory_order_relaxed);
		end.store(args.idxEnd, std::memory_order_relaxed);
	};

	const auto max = std::numeric_limits<uint32_t>::max();
	const auto handle = tp.sched_par(GAIA_MOV(job), max, max);
	tp.wait(handle);

	CHECK(calls.load(std::memory_order_relaxed) == 1);
	CHECK(begin.load(std::memory_order_relaxed) == 0);
	CHECK(end.load(std::memory_order_relaxed) == max);
}

TEST_CASE("Multithreading - ScheduleParallel without matching workers") {
	auto& tp = mt::ThreadPool::get();
	tp.set_max_workers(1, 1);

	std::atomic_uint32_t items = 0;
	mt::JobParallel job;
	job.priority = mt::JobPriority::Low;
	job.func = [&](const mt::JobArgs& args) {
		items.fetch_add(args.idxEnd - args.idxStart, std::memory_order_relaxed);
	};

	const auto handle = tp.sched_par(GAIA_MOV(job), 64, 0);
	tp.wait(handle);

	CHECK(items.load(std::memory_order_relaxed) == 64);
}

TEST_CASE("ECS - Query uses external scheduler") {
	TestWorld twld;
	ExternalSchedProbe probe;
	wld.set_sched(probe.sched());

	constexpr uint32_t EntityCount = 37;
	GAIA_FOR(EntityCount) {
		auto e = wld.add();
		wld.add<ExternalExecProbeComp>(e, {i});
	}

	uint32_t sum = 0;
	auto q = wld.query().all<ExternalExecProbeComp>();
	q.each(
			[&](const ExternalExecProbeComp& comp) {
				sum += comp.value;
			},
			ecs::QueryExecType::ParallelEff);

	CHECK(probe.runParallelCalls == 1);
	CHECK(probe.waitCalls == 1);
	CHECK(probe.delCalls == 1);
	CHECK(probe.invokeCalls >= 1);
	CHECK(probe.itemsProcessed == probe.lastItemCount);
	CHECK(probe.lastExecType == ecs::QueryExecType::ParallelEff);
	CHECK(probe.lastItemCount >= 1);
	CHECK(sum == (EntityCount - 1) * EntityCount / 2);
}

#if GAIA_OBSERVERS_ENABLED
TEST_CASE("ECS - Parallel query writes notify OnSet observers on the caller thread") {
	auto& tp = mt::ThreadPool::get();
	const auto threads = tp.hw_thread_cnt();
	tp.set_max_workers(threads, threads);

	TestWorld twld;

	// Enough entities to span many chunks. A small count fits into a single batch,
	// the work never fans out, and the test would pass vacuously.
	constexpr uint32_t EntityCount = 20000;

	const auto mainThread = std::this_thread::get_id();
	std::atomic_uint32_t observerCalls = 0;
	std::atomic_uint32_t observerForeignThreadCalls = 0;

	(void)wld.observer()
			.event(ecs::ObserverEvent::OnSet)
			.all<Position>()
			.on_each([&](ecs::Entity, const Position&) {
				observerCalls.fetch_add(1, std::memory_order_relaxed);
				if (std::this_thread::get_id() != mainThread)
					observerForeignThreadCalls.fetch_add(1, std::memory_order_relaxed);
			})
			.entity();

	GAIA_FOR(EntityCount) {
		auto e = wld.add();
		wld.add<Position>(e, {float(i), 0.0F, 0.0F});
		wld.add<Acceleration>(e, {1.0F, 2.0F, 3.0F});
	}

	observerCalls.store(0, std::memory_order_relaxed);
	observerForeignThreadCalls.store(0, std::memory_order_relaxed);

	auto q = wld.query().all<Position&>().all<const Acceleration>();
	auto job = q.job(
			[](ecs::Iter& it) {
				auto pos = it.view_mut<Position>(0);
				auto acc = it.view<Acceleration>(1);
				GAIA_FOR_(it.size(), i) {
					pos[i].x += acc[i].x;
					pos[i].y += acc[i].y;
				}
			},
			ecs::QueryExecType::Parallel);
	job.submit();
	job.wait();
	job.del();

	// Observers must fire exactly once per written entity and never from a worker thread.
	CHECK(observerCalls.load(std::memory_order_relaxed) == EntityCount);
	CHECK(observerForeignThreadCalls.load(std::memory_order_relaxed) == 0);

	// The payload has to match what a serial run would have produced.
	uint32_t rows = 0;
	double sum = 0.0;
	wld.query().all<const Position>().each([&](ecs::Iter& it) {
		auto pos = it.view<Position>(0);
		GAIA_FOR_(it.size(), i) {
			++rows;
			sum += (double)pos[i].x + (double)pos[i].y;
		}
	});
	CHECK(rows == EntityCount);
	CHECK(sum == doctest::Approx((double)EntityCount * (EntityCount - 1) / 2.0 + (double)EntityCount * 3.0));
}
#endif

// Parallel writes bump component versions on worker threads. When a sorted query on the
// written component is registered, that reaches QueryInfo::invalidate_sort
// (Chunk::update_world_version -> world_invalidate_sorted_queries_for_entity) from every
// worker concurrently - a non-atomic flag write that is a data race under TSan. This keeps
// the scenario covered and asserts the cached sorted order stays valid after a parallel write.
TEST_CASE("ECS - Parallel query writes keep sorted-query cache valid") {
	auto& tp = mt::ThreadPool::get();
	const auto threads = tp.hw_thread_cnt();
	tp.set_max_workers(threads, threads);

	TestWorld twld;

	constexpr uint32_t EntityCount = 20000;

	// Register a sorted query keyed by Position so the parallel write below reaches the
	// sorted-query invalidation path (invalidate_sort) from worker threads.
	const auto sortByX = []([[maybe_unused]] const ecs::World& world, const void* pData0, const void* pData1) {
		const auto& p0 = *static_cast<const Position*>(pData0);
		const auto& p1 = *static_cast<const Position*>(pData1);
		return (p0.x < p1.x) ? -1 : ((p0.x > p1.x) ? 1 : 0);
	};
	auto qSorted = wld.query().all<Position>().sort_by<Position>(sortByX);
	qSorted.fetch(); // compile and register into the query cache

	// Start Pos.x descending so a correct ascending re-sort is distinguishable.
	GAIA_FOR(EntityCount) {
		auto e = wld.add();
		wld.add<Position>(e, {float(EntityCount - 1 - i), 0.0F, 0.0F});
		wld.add<Acceleration>(e, {1.0F, 2.0F, 3.0F});
	}

	// Parallel write that mutates Position across many chunks: worker threads bump component
	// versions and invalidate the cached sorted slices concurrently with each other.
	auto q = wld.query().all<Position&>().all<const Acceleration>();
	auto job = q.job(
			[](ecs::Iter& it) {
				auto pos = it.view_mut<Position>(0);
				auto acc = it.view<Acceleration>(1);
				GAIA_FOR_(it.size(), i) {
					pos[i].x += acc[i].x;
					pos[i].y += acc[i].y;
				}
			},
			ecs::QueryExecType::Parallel);
	job.submit();
	job.wait();
	job.del();

	// The cache must still yield strictly ascending Pos.x after the parallel write.
	float prev = -std::numeric_limits<float>::max();
	uint32_t rows = 0;
	qSorted.each([&](ecs::Iter& it) {
		auto pos = it.view<Position>(0);
		GAIA_FOR_(it.size(), i) {
			CHECK(pos[i].x >= prev);
			prev = pos[i].x;
			++rows;
		}
	});
	CHECK(rows == EntityCount);
}

TEST_CASE("ECS - Systems use external scheduler") {
	TestWorld twld;
	ExternalSchedProbe probe;
	wld.set_sched(probe.sched());

	constexpr uint32_t EntityCount = 19;
	GAIA_FOR(EntityCount) {
		auto e = wld.add();
		wld.add<ExternalExecProbeComp>(e, {1});
	}

	uint32_t hits = 0;
	wld.system()
			.all<ExternalExecProbeComp>()
			.mode(ecs::QueryExecType::Parallel)
			.on_each([&](const ExternalExecProbeComp&) {
				++hits;
			});

	wld.update();

	CHECK(probe.runParallelCalls == 0);
	CHECK(probe.addTaskCalls == 0);
	CHECK(probe.addParallelCalls == 1);
	CHECK(probe.submitCalls == 1);
	CHECK(probe.waitCalls == 1);
	CHECK(probe.delCalls == 1);
	CHECK(probe.lastExecType == ecs::QueryExecType::Parallel);
	CHECK(probe.itemsProcessed == probe.lastItemCount);
	CHECK(probe.lastItemCount >= 1);
	CHECK(hits == EntityCount);
}

TEST_CASE("ECS - System update wires parallel job dependencies from query access") {
	TestWorld twld;
	ExternalSchedProbe probe;
	wld.set_sched(probe.sched());

	constexpr uint32_t EntityCount = 17;
	GAIA_FOR(EntityCount) {
		auto e = wld.add();
		wld.add<Position>(e, {float(i), 0.0F, 0.0F});
		wld.add<Acceleration>(e, {1.0F, 0.0F, 0.0F});
	}

	uint32_t posWritesA = 0;
	uint32_t posWritesB = 0;
	uint32_t accelReads = 0;
	wld.system().all<Position&>().mode(ecs::QueryExecType::Parallel).on_each([&](ecs::Iter& it) {
		posWritesA += (uint32_t)it.entity_rows().size();
	});
	wld.system().all<Position&>().mode(ecs::QueryExecType::Parallel).on_each([&](ecs::Iter& it) {
		posWritesB += (uint32_t)it.entity_rows().size();
	});
	wld.system().all<const Acceleration>().mode(ecs::QueryExecType::Parallel).on_each([&](ecs::Iter& it) {
		accelReads += (uint32_t)it.entity_rows().size();
	});

	wld.update();

	CHECK(probe.addParallelCalls == 3);
	CHECK(probe.submitCalls == 3);
	CHECK(probe.waitCalls == 3);
	CHECK(probe.delCalls == 3);
	CHECK(probe.depCalls == 1);
	CHECK(probe.depFirst[0].value[0] == 1);
	CHECK(probe.depSecond[0].value[0] == 2);
	CHECK(probe.waitsBeforeParallelAdd[1] == 0);
	CHECK(probe.waitsBeforeParallelAdd[2] == 0);
	CHECK(posWritesA == EntityCount);
	CHECK(posWritesB == EntityCount);
	CHECK(accelReads == EntityCount);
}

TEST_CASE("ECS - Presence-only system terms omit payload dependency edges") {
	for (const bool presenceOnly: {false, true}) {
		TestWorld twld;
		ExternalSchedProbe probe;
		wld.set_sched(probe.sched());
		const auto entity = wld.add();
		wld.add<Position>(entity, {1, 0, 0});
		wld.add<Acceleration>(entity, {2, 0, 0});

		auto reader = wld.system().all<Position&>().all<const Acceleration>().mode(ecs::QueryExecType::Parallel);
		if (presenceOnly)
			reader.no_access();
		reader.on_each([](Position& position) {
			position.x += 1;
		});

		wld.system().all<Acceleration&>().mode(ecs::QueryExecType::Parallel).on_each([](Acceleration& acceleration) {
			acceleration.x += 1;
		});

		wld.update();
		CHECK(probe.addParallelCalls == 2);
		CHECK(probe.submitCalls == 2);
		CHECK(probe.depCalls == (presenceOnly ? 0 : 1));
		CHECK(probe.waitsBeforeParallelAdd[1] == 0);
		CHECK(wld.get<Position>(entity).x == 2);
		CHECK(wld.get<Acceleration>(entity).x == 3);
	}
}

TEST_CASE("ECS - Pair payload defaults determine scheduler dependency edges") {
	for (const uint32_t mode: {0U, 1U, 2U}) {
		TestWorld twld;
		ExternalSchedProbe probe;
		wld.set_sched(probe.sched());
		const auto relation = mode == 0 ? wld.add<Empty>().entity : wld.add<Position>().entity;
		const auto target = wld.add();
		const auto pair = ecs::Pair(relation, target);
		const auto entity = wld.add();
		wld.add(entity, pair);
		uint32_t readRows = 0;
		uint32_t writeRows = 0;
		auto read = wld.system().all(pair).mode(ecs::QueryExecType::Parallel);
		if (mode == 2)
			read.no_access();
		read.on_each([&](ecs::Iter& it) {
			readRows += it.size();
		});
		wld.system()
				.all(pair, ecs::QueryTermOptions{}.write())
				.mode(ecs::QueryExecType::Parallel)
				.on_each([&](ecs::Iter& it) {
					writeRows += it.size();
				});
		wld.update();
		CHECK(probe.addParallelCalls == 2);
		CHECK(probe.submitCalls == 2);
		CHECK(probe.waitCalls == 2);
		CHECK(probe.depCalls == (mode == 1 ? 1 : 0));
		CHECK(probe.waitsBeforeParallelAdd[1] == 0);
		CHECK(readRows == 1);
		CHECK(writeRows == 1);
	}
}

TEST_CASE("ECS - Optional system payload access determines dependency edges") {
	for (const auto access: {ecs::QueryAccess::Read, ecs::QueryAccess::Write, ecs::QueryAccess::Match}) {
		TestWorld twld;
		ExternalSchedProbe probe;
		wld.set_sched(probe.sched());
		const auto present = wld.add();
		wld.add<Position>(present, {1, 0, 0});
		wld.add<Acceleration>(present, {2, 0, 0});
		const auto absent = wld.add();
		wld.add<Position>(absent, {3, 0, 0});

		uint32_t rows = 0;
		float readValue = 0;
		auto optional = wld.system().all<Position&>().mode(ecs::QueryExecType::Parallel);
		if (access == ecs::QueryAccess::Write)
			optional.any<Acceleration&>();
		else
			optional.any<const Acceleration>();
		if (access == ecs::QueryAccess::Match)
			optional.no_access();
		optional.on_each([&](ecs::Iter& it) {
			rows += it.size();
			auto positions = it.view_mut<Position>();
			GAIA_EACH(it) positions[i].x += 1;
			if (access == ecs::QueryAccess::Match || !it.has<Acceleration>())
				return;
			if (access == ecs::QueryAccess::Write) {
				auto values = it.view_mut<Acceleration>();
				GAIA_EACH(it) values[i].x += 2;
			} else {
				auto values = it.view<Acceleration>();
				GAIA_EACH(it) readValue += values[i].x;
			}
		});
		wld.system().all<Acceleration&>().mode(ecs::QueryExecType::Parallel).on_each([](Acceleration& value) {
			value.x += 1;
		});

		wld.update();
		CHECK(probe.addParallelCalls == 2);
		CHECK(probe.submitCalls == 2);
		CHECK(probe.waitCalls == 2);
		CHECK(probe.depCalls == (access == ecs::QueryAccess::Match ? 0 : 1));
		CHECK(probe.waitsBeforeParallelAdd[1] == 0);
		CHECK(rows == 2);
		CHECK(readValue == (access == ecs::QueryAccess::Read ? 2 : 0));
		CHECK(wld.get<Position>(present).x == 2);
		CHECK(wld.get<Position>(absent).x == 4);
		CHECK(wld.get<Acceleration>(present).x == (access == ecs::QueryAccess::Write ? 5 : 3));
		CHECK_FALSE(wld.has<Acceleration>(absent));
	}
}

TEST_CASE("ECS - System update wires custom access dependencies") {
	TestWorld twld;
	ExternalSchedProbe probe;
	wld.set_sched(probe.sched());

	constexpr uint32_t EntityCount = 13;
	GAIA_FOR(EntityCount) {
		auto e = wld.add();
		wld.add<Position>(e, {float(i), 0.0F, 0.0F});
	}

	uint32_t writerHits = 0;
	uint32_t readerHits = 0;
	uint32_t independentHits = 0;
	wld.system()
			.all<const Position>()
			.writes<Acceleration>()
			.mode(ecs::QueryExecType::Parallel)
			.on_each([&](ecs::Iter& it) {
				writerHits += (uint32_t)it.entity_rows().size();
			});
	wld.system()
			.all<const Position>()
			.reads<Acceleration>()
			.mode(ecs::QueryExecType::Parallel)
			.on_each([&](ecs::Iter& it) {
				readerHits += (uint32_t)it.entity_rows().size();
			});
	wld.system().all<const Position>().reads<Scale>().mode(ecs::QueryExecType::Parallel).on_each([&](ecs::Iter& it) {
		independentHits += (uint32_t)it.entity_rows().size();
	});

	wld.update();

	CHECK(probe.addParallelCalls == 3);
	CHECK(probe.submitCalls == 3);
	CHECK(probe.depCalls == 1);
	CHECK(probe.depFirst[0].value[0] == 1);
	CHECK(probe.depSecond[0].value[0] == 2);
	CHECK(probe.waitsBeforeParallelAdd[1] == 0);
	CHECK(probe.waitsBeforeParallelAdd[2] == 0);
	CHECK(writerHits == EntityCount);
	CHECK(readerHits == EntityCount);
	CHECK(independentHits == EntityCount);
}

TEST_CASE("ECS - System update wires shared context resource dependencies") {
	struct SharedContext {
		uint32_t value = 0;
	};

	TestWorld twld;
	ExternalSchedProbe probe;
	wld.set_sched(probe.sched());

	constexpr uint32_t EntityCount = 11;
	GAIA_FOR(EntityCount) {
		auto e = wld.add();
		wld.add<Position>(e, {float(i), 0.0F, 0.0F});
	}

	SharedContext context{};
	const auto contextResource = wld.add();
	uint32_t observed = 0;
	wld.system()
			.ctx(&context)
			.all<const Position>()
			.writes(contextResource)
			.mode(ecs::QueryExecType::Parallel)
			.on_each([](ecs::Iter& it) {
				auto& ctx = *static_cast<SharedContext*>(it.ctx());
				ctx.value += (uint32_t)it.entity_rows().size();
			});
	wld.system()
			.ctx(&context)
			.all<const Position>()
			.reads(contextResource)
			.mode(ecs::QueryExecType::Parallel)
			.on_each([&](ecs::Iter& it) {
				const auto& ctx = *static_cast<const SharedContext*>(it.ctx());
				observed += ctx.value;
			});

	wld.update();

	CHECK(probe.addParallelCalls == 2);
	CHECK(probe.submitCalls == 2);
	CHECK(probe.depCalls == 1);
	CHECK(probe.depFirst[0].value[0] == 1);
	CHECK(probe.depSecond[0].value[0] == 2);
	CHECK(probe.waitsBeforeParallelAdd[1] == 0);
	CHECK(context.value == EntityCount);
	CHECK(observed == EntityCount);
}

TEST_CASE("ECS - System update treats phase boundaries as depth-first job barriers") {
	TestWorld twld;
	ExternalSchedProbe probe;
	wld.set_sched(probe.sched());

	constexpr uint32_t EntityCount = 7;
	GAIA_FOR(EntityCount) {
		auto e = wld.add();
		wld.add<Position>(e, {float(i), 0.0F, 0.0F});
		wld.add<Acceleration>(e, {1.0F, 0.0F, 0.0F});
	}

	const auto phaseA = wld.add();
	const auto phaseB = wld.add();
	wld.add(phaseB, {ecs::DependsOn, phaseA});

	uint32_t phaseAHits = 0;
	uint32_t phaseBHits = 0;
	wld.system().phase(phaseA).all<Position&>().mode(ecs::QueryExecType::Parallel).on_each([&](ecs::Iter& it) {
		CHECK(phaseBHits == EntityCount);
		phaseAHits += (uint32_t)it.entity_rows().size();
	});
	wld.system().phase(phaseB).all<const Acceleration>().mode(ecs::QueryExecType::Parallel).on_each([&](ecs::Iter& it) {
		CHECK(probe.submitCalls == 1);
		CHECK(probe.waitCalls == 0);
		CHECK(probe.delCalls == 0);
		CHECK(phaseAHits == 0);
		phaseBHits += (uint32_t)it.entity_rows().size();
	});

	wld.update();

	CHECK(probe.addParallelCalls == 2);
	CHECK(probe.submitCalls == 2);
	CHECK(probe.waitCalls == 2);
	CHECK(probe.delCalls == 2);
	CHECK(probe.depCalls == 0);
	CHECK(phaseAHits == EntityCount);
	CHECK(phaseBHits == EntityCount);
}

TEST_CASE("ECS - systems_run(phase) prepares only that phase's scheduler jobs") {
	TestWorld twld;
	ExternalSchedProbe probe;
	wld.set_sched(probe.sched());

	constexpr uint32_t EntityCount = 7;
	GAIA_FOR(EntityCount) {
		auto e = wld.add();
		wld.add<Position>(e, {float(i), 0.0F, 0.0F});
		wld.add<Acceleration>(e, {1.0F, 0.0F, 0.0F});
	}

	const auto phaseA = wld.add();
	const auto phaseB = wld.add();
	wld.add(phaseB, {ecs::DependsOn, phaseA});

	uint32_t phaseAHits = 0;
	uint32_t phaseBHits = 0;
	wld.system().phase(phaseA).all<Position&>().mode(ecs::QueryExecType::Parallel).on_each([&](ecs::Iter& it) {
		CHECK(phaseBHits == EntityCount);
		phaseAHits += (uint32_t)it.entity_rows().size();
	});
	wld.system().phase(phaseB).all<const Acceleration>().mode(ecs::QueryExecType::Parallel).on_each([&](ecs::Iter& it) {
		CHECK(phaseAHits == 0);
		phaseBHits += (uint32_t)it.entity_rows().size();
	});

	wld.systems_run(phaseB);
	CHECK(probe.addParallelCalls == 1);
	CHECK(probe.submitCalls == 1);
	CHECK(probe.waitCalls == 1);
	CHECK(probe.delCalls == 1);
	CHECK(phaseAHits == 0);
	CHECK(phaseBHits == EntityCount);

	wld.systems_run(phaseA);
	CHECK(probe.addParallelCalls == 2);
	CHECK(probe.submitCalls == 2);
	CHECK(probe.waitCalls == 2);
	CHECK(probe.delCalls == 2);
	CHECK(phaseAHits == EntityCount);
	CHECK(phaseBHits == EntityCount);
}

TEST_CASE("ECS - System update treats main-thread systems as job barriers") {
	TestWorld twld;
	ExternalSchedProbe probe;
	wld.set_sched(probe.sched());

	constexpr uint32_t EntityCount = 11;
	GAIA_FOR(EntityCount) {
		auto e = wld.add();
		wld.add<Position>(e, {float(i), 0.0F, 0.0F});
		wld.add<Acceleration>(e, {1.0F, 0.0F, 0.0F});
	}

	uint32_t beforeHits = 0;
	uint32_t mainHits = 0;
	uint32_t afterHits = 0;
	wld.system().all<Position&>().mode(ecs::QueryExecType::Parallel).on_each([&](ecs::Iter& it) {
		beforeHits += (uint32_t)it.entity_rows().size();
	});
	wld.system().all<const Position>().main_thread().mode(ecs::QueryExecType::Parallel).on_each([&](ecs::Iter& it) {
		mainHits += (uint32_t)it.entity_rows().size();
		CHECK(probe.submitCalls == 1);
		CHECK(probe.waitCalls == 1);
		CHECK(probe.delCalls == 1);
	});
	wld.system().all<const Acceleration>().mode(ecs::QueryExecType::Parallel).on_each([&](ecs::Iter& it) {
		afterHits += (uint32_t)it.entity_rows().size();
	});

	wld.update();

	CHECK(probe.addParallelCalls == 2);
	CHECK(probe.submitCalls == 2);
	CHECK(probe.waitCalls == 3);
	CHECK(probe.delCalls == 3);
	CHECK(probe.depCalls == 0);
	CHECK(beforeHits == EntityCount);
	CHECK(mainHits == EntityCount);
	CHECK(afterHits == EntityCount);
}

template <typename TQueue>
void TestJobQueue_PushPopSteal(bool reverse) {
	mt::JobHandle handle;
	TQueue q;
	bool res;

	for (uint32_t i = 0; i < 5; ++i) {
		CHECK(q.empty());
		res = q.try_push(mt::JobHandle(1, 0, 0));
		CHECK(res);
		CHECK_FALSE(q.empty());
		res = q.try_push(mt::JobHandle(2, 0, 0));
		CHECK(res);
		CHECK_FALSE(q.empty());
		res = q.try_push(mt::JobHandle(3, 0, 0));
		CHECK(res);
		CHECK_FALSE(q.empty());

		res = q.try_pop(handle);
		CHECK(res);
		CHECK_FALSE(q.empty());
		res = q.try_pop(handle);
		CHECK(res);
		CHECK_FALSE(q.empty());
		res = q.try_pop(handle);
		CHECK(res);
		CHECK(q.empty());
		res = q.try_pop(handle);
		CHECK_FALSE(res);
		CHECK(q.empty());
		res = q.try_pop(handle);
		CHECK_FALSE(res);
		CHECK(q.empty());
		res = q.try_pop(handle);
		CHECK_FALSE(res);
		CHECK(q.empty());
	}

	{
		mt::JobHandle handles[3] = {mt::JobHandle(1, 0, 0), mt::JobHandle(2, 0, 0), mt::JobHandle(3, 0, 0)};
		res = q.try_push(std::span(handles, 3));
		CHECK(res);
		CHECK_FALSE(q.empty());

		res = q.try_pop(handle);
		CHECK(res);
		CHECK_FALSE(q.empty());
		res = q.try_pop(handle);
		CHECK(res);
		CHECK_FALSE(q.empty());
		res = q.try_pop(handle);
		CHECK(res);
		CHECK(q.empty());
		res = q.try_pop(handle);
		CHECK_FALSE(res);
		CHECK(q.empty());
		res = q.try_pop(handle);
		CHECK_FALSE(res);
		CHECK(q.empty());
		res = q.try_pop(handle);
		CHECK_FALSE(res);
		CHECK(q.empty());
	}

	{
		CHECK(q.empty());
		(void)q.try_push(mt::JobHandle(1, 0, 0));
		CHECK_FALSE(q.empty());
		(void)q.try_push(mt::JobHandle(2, 0, 0));
		CHECK_FALSE(q.empty());

		res = q.try_pop(handle);
		CHECK(res);
		CHECK_FALSE(q.empty());
		if (reverse)
			CHECK(handle.id() == 1);
		else
			CHECK(handle.id() == 2);

		res = q.try_pop(handle);
		CHECK(res);
		CHECK(q.empty());
		if (reverse)
			CHECK(handle.id() == 2);
		else
			CHECK(handle.id() == 1);

		res = q.try_pop(handle);
		CHECK_FALSE(res);
		CHECK(q.empty());
	}

	{
		(void)q.try_push(mt::JobHandle(1, 0, 0));
		CHECK_FALSE(q.empty());
		(void)q.try_push(mt::JobHandle(2, 0, 0));
		CHECK_FALSE(q.empty());

		res = q.try_steal(handle);
		CHECK(res);
		CHECK_FALSE(q.empty());
		if (reverse)
			CHECK(handle.id() == 2);
		else
			CHECK(handle.id() == 1);

		res = q.try_steal(handle);
		CHECK(res);
		CHECK(q.empty());
		if (reverse)
			CHECK(handle.id() == 1);
		else
			CHECK(handle.id() == 2);

		res = q.try_steal(handle);
		CHECK(res);
		CHECK(handle == (mt::JobHandle)mt::JobNull_t{});
		CHECK(q.empty());
	}
}

template <typename TQueue>
void TestJobQueue_PushPop(bool reverse) {
	mt::JobHandle handle;
	TQueue q;

	{
		q.try_push(mt::JobHandle(1, 0, 0));
		q.try_push(mt::JobHandle(2, 0, 0));

		auto res = q.try_pop(handle);
		CHECK(res);
		if (reverse)
			CHECK(handle.id() == 1);
		else
			CHECK(handle.id() == 2);

		res = q.try_pop(handle);
		CHECK(res);
		if (reverse)
			CHECK(handle.id() == 2);
		else
			CHECK(handle.id() == 1);

		res = q.try_pop(handle);
		CHECK_FALSE(res);
	}
}

constexpr uint32_t JobQueueMTTesterItems = 500;

template <typename TQueue>
struct JobQueueMTTester_PushPopSteal {
	using QueueType = TQueue;

	TQueue* q;
	std::atomic_bool* terminate;
	uint32_t thread_idx;

	std::thread t;
	uint32_t processed = 0;

	JobQueueMTTester_PushPopSteal(TQueue* q_, std::atomic_bool* terminate_, uint32_t idx):
			q(q_), terminate(terminate_), thread_idx(idx) {}
	JobQueueMTTester_PushPopSteal() = default;

	void init() {
		processed = 0;
		t = std::thread([this]() {
			run();
		});
	}

	void fini() {
		if (t.joinable())
			t.join();
	}

	void run() {
		mt::JobHandle handle;

		if (0 == thread_idx) {
			rnd::pseudo_random rng{};
			uint32_t itemsToInsert = JobQueueMTTesterItems;

			// This thread generates 2 items per tick and consumes one
			while (itemsToInsert > 0) {
				// Keep inserting items
				if (!q->try_push(mt::JobHandle(itemsToInsert, 0, 0))) {
					std::this_thread::yield();
					continue;
				}

				--itemsToInsert;

				if (rng.range(0, 1) == 0)
					std::this_thread::yield();

				if (!q->try_pop(handle))
					std::this_thread::yield();
				else
					++processed;
			}

			// Make sure all items are consumed
			while (!q->empty())
				std::this_thread::yield();
			terminate->store(true, std::memory_order_release);
		} else {
			while (!terminate->load(std::memory_order_acquire)) {
				// Other threads steal work
				const bool res = q->try_steal(handle);

				// Failed race, try again
				if (!res)
					continue;

				// Empty queue, wait a bit and try again
				if (res && handle == (mt::JobHandle)mt::JobNull_t{}) {
					std::this_thread::yield();
					continue;
				}

				// Processed
				++processed;
			}
		}
	}
};

template <typename TQueue>
struct JobQueueMTTester_PushPop {
	using QueueType = TQueue;

	TQueue* q;
	std::atomic_bool* terminate;
	uint32_t thread_idx;

	std::thread t;
	uint32_t processed = 0;

	JobQueueMTTester_PushPop(TQueue* q_, std::atomic_bool* terminate_, uint32_t idx):
			q(q_), terminate(terminate_), thread_idx(idx) {}
	JobQueueMTTester_PushPop() = default;

	void init() {
		processed = 0;
		t = std::thread([this]() {
			run();
		});
	}

	void fini() {
		if (t.joinable())
			t.join();
	}

	void run() {
		mt::JobHandle handle;

		if (0 == thread_idx) {
			rnd::pseudo_random rng{};
			uint32_t itemsToInsert = JobQueueMTTesterItems;

			// This thread generates 2 items per tick and consumes one
			while (itemsToInsert > 0) {
				// Keep inserting items
				if (!q->try_push(mt::JobHandle(itemsToInsert, 0, 0))) {
					std::this_thread::yield();
					continue;
				}

				--itemsToInsert;

				if (rng.range(0, 1) == 0)
					std::this_thread::yield();

				if (!q->try_pop(handle))
					std::this_thread::yield();
				else
					++processed;
			}

			// Make sure all items are consumed
			while (!q->empty())
				std::this_thread::yield();
			terminate->store(true, std::memory_order_release);
		} else {
			while (!terminate->load(std::memory_order_acquire)) {
				// Other threads steal work
				if (!q->try_pop(handle)) {
					std::this_thread::yield();
					continue;
				}

				++processed;
			}
		}
	}
};

template <typename TTestType>
void TestJobQueueMT(uint32_t threadCnt) {
	CHECK(threadCnt > 1);

	typename TTestType::QueueType q;
	std::atomic_bool terminate = false;
	cnt::darray<TTestType> testers;
	GAIA_FOR(threadCnt) testers.push_back(TTestType(&q, &terminate, i));

	GAIA_FOR_(100, j) {
		GAIA_FOR(threadCnt) testers[i].init();
		GAIA_FOR(threadCnt) testers[i].fini();
		uint32_t total = 0;
		GAIA_FOR(threadCnt) {
			total += testers[i].processed;
		}
		CHECK(total == JobQueueMTTesterItems);
		terminate = false;
	}
}

TEST_CASE("JobQueue") {
	using jc = mt::JobQueue<1024>;
	using mpmc = mt::MpmcQueue<mt::JobHandle, 1024>;

	SUBCASE("Basic") {
		TestJobQueue_PushPopSteal<jc>(false);
		TestJobQueue_PushPop<mpmc>(true);
	}

	using mt_tester_jc = JobQueueMTTester_PushPopSteal<jc>;
	using mt_tester_mpmc = JobQueueMTTester_PushPop<mpmc>;

	SUBCASE("MT - 2 threads") {
		TestJobQueueMT<mt_tester_jc>(2);
		TestJobQueueMT<mt_tester_mpmc>(2);
	}

	SUBCASE("MT - 4 threads") {
		TestJobQueueMT<mt_tester_jc>(4);
		TestJobQueueMT<mt_tester_mpmc>(4);
	}

	SUBCASE("MT - 16 threads") {
		TestJobQueueMT<mt_tester_jc>(16);
		TestJobQueueMT<mt_tester_mpmc>(16);
	}
}

template <typename Func>
void Run_Schedule_Simple(
		const uint32_t* pArr, uint32_t* pRes, uint32_t jobCnt, uint32_t ItemsPerJob, Func func, uint32_t depCnt) {
	auto& tp = mt::ThreadPool::get();
	std::atomic_uint32_t cnt = 0;

	auto* pHandles = (mt::JobHandle*)alloca(sizeof(mt::JobHandle) * jobCnt);
	GAIA_FOR(jobCnt) {
		mt::Job job;
		job.func = [&, i, func]() {
			const auto idxStart = i * ItemsPerJob;
			const auto idxEnd = (i + 1) * ItemsPerJob;
			pRes[i] += func({pArr + idxStart, idxEnd - idxStart});
			cnt.fetch_add(1, std::memory_order_relaxed);
		};
		pHandles[i] = tp.add(GAIA_MOV(job));
	}

	auto* pDepHandles = (mt::JobHandle*)alloca(sizeof(mt::JobHandle) * depCnt);
	GAIA_FOR(depCnt) {
		mt::Job dependencyJob;
		dependencyJob.func = [&]() {
			const bool isLast = cnt.load(std::memory_order_acquire) == jobCnt;
			CHECK(isLast);
		};
		pDepHandles[i] = tp.add(GAIA_MOV(dependencyJob));
		tp.dep(std::span(pHandles, jobCnt), pDepHandles[i]);
		tp.submit(pDepHandles[i]);
	}

	tp.submit(std::span(pHandles, jobCnt));

	GAIA_FOR(depCnt) {
		tp.wait(pDepHandles[i]);
	}

	GAIA_FOR(jobCnt) CHECK(pRes[i] == ItemsPerJob);
	CHECK(cnt == jobCnt);
}

TEST_CASE("Multithreading - Schedule") {
	auto& tp = mt::ThreadPool::get();

	constexpr uint32_t JobCount = 64;
	constexpr uint32_t ItemsPerJob = 5000;
	constexpr uint32_t N = JobCount * ItemsPerJob;

	cnt::sarray<uint32_t, JobCount> res;

	cnt::darr<uint32_t> arr;
	arr.resize(N);
	GAIA_EACH(arr) arr[i] = 1;

	SUBCASE("Max workers") {
		const auto threads = tp.hw_thread_cnt();
		tp.set_max_workers(threads, threads);

		GAIA_FOR(res.max_size()) res[i] = 0;
		Run_Schedule_Simple(arr.data(), res.data(), JobCount, ItemsPerJob, JobSystemFunc, 1);
	}
	SUBCASE("Max workers Deps2") {
		const auto threads = tp.hw_thread_cnt();
		tp.set_max_workers(threads, threads);

		GAIA_FOR(res.max_size()) res[i] = 0;
		Run_Schedule_Simple(arr.data(), res.data(), JobCount, ItemsPerJob, JobSystemFunc, 2);
	}
	SUBCASE("Max workers Deps3") {
		const auto threads = tp.hw_thread_cnt();
		tp.set_max_workers(threads, threads);

		GAIA_FOR(res.max_size()) res[i] = 0;
		Run_Schedule_Simple(arr.data(), res.data(), JobCount, ItemsPerJob, JobSystemFunc, 3);
	}
	SUBCASE("Max workers Deps4") {
		const auto threads = tp.hw_thread_cnt();
		tp.set_max_workers(threads, threads);

		GAIA_FOR(res.max_size()) res[i] = 0;
		Run_Schedule_Simple(arr.data(), res.data(), JobCount, ItemsPerJob, JobSystemFunc, 4);
	}
	SUBCASE("0 workers") {
		tp.set_max_workers(0, 0);

		GAIA_FOR(res.max_size()) res[i] = 0;
		Run_Schedule_Simple(arr.data(), res.data(), JobCount, ItemsPerJob, JobSystemFunc, 1);
	}
	SUBCASE("0 workers Deps2") {
		tp.set_max_workers(0, 0);

		GAIA_FOR(res.max_size()) res[i] = 0;
		Run_Schedule_Simple(arr.data(), res.data(), JobCount, ItemsPerJob, JobSystemFunc, 2);
	}
	SUBCASE("0 workers Deps3") {
		tp.set_max_workers(0, 0);

		GAIA_FOR(res.max_size()) res[i] = 0;
		Run_Schedule_Simple(arr.data(), res.data(), JobCount, ItemsPerJob, JobSystemFunc, 3);
	}
	SUBCASE("0 workers Deps4") {
		tp.set_max_workers(0, 0);

		GAIA_FOR(res.max_size()) res[i] = 0;
		Run_Schedule_Simple(arr.data(), res.data(), JobCount, ItemsPerJob, JobSystemFunc, 4);
	}
}
