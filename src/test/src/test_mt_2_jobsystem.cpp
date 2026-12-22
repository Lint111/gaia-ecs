#include "test_common.h"
#include <chrono>
#include <condition_variable>
#include <limits>
#include <mutex>
#include <thread>
#include "test_mt_shared.h"

//! Iterations of the lost-wakeup regression test (see "Multithreading - wait on a parallel sync job ...").
static constexpr uint32_t LostWakeupIters = 200000;

TEST_CASE("Multithreading - Priority dependent jobs keep queue ownership") {
	auto& tp = mt::ThreadPool::get();
	tp.set_max_workers(3, 1);

	std::atomic_bool highRanOnHighWorker = false;
	std::atomic_bool lowRanOnLowWorker = false;
	std::atomic_bool lowDone = false;

	mt::Job highJob;
	highJob.flags = mt::JobCreationFlags::ManualDelete;
	highJob.priority = mt::JobPriority::High;
	highJob.func = [&]() {
		auto* ctx = mt::detail::tl_workerCtx;
		highRanOnHighWorker.store(
				ctx != nullptr && ctx->workerIdx != 0 && ctx->prio == mt::JobPriority::High, std::memory_order_release);
	};

	mt::Job lowJob;
	lowJob.flags = mt::JobCreationFlags::ManualDelete;
	lowJob.priority = mt::JobPriority::Low;
	lowJob.func = [&]() {
		auto* ctx = mt::detail::tl_workerCtx;
		lowRanOnLowWorker.store(
				ctx != nullptr && ctx->workerIdx != 0 && ctx->prio == mt::JobPriority::Low, std::memory_order_release);
		lowDone.store(true, std::memory_order_release);
	};

	const auto highHandle = tp.add(GAIA_MOV(highJob));
	const auto lowHandle = tp.add(GAIA_MOV(lowJob));
	tp.dep(highHandle, lowHandle);
	tp.submit(lowHandle);
	tp.submit(highHandle);

	const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
	while (!lowDone.load(std::memory_order_acquire) && std::chrono::steady_clock::now() < deadline)
		std::this_thread::yield();

	CHECK(highRanOnHighWorker.load(std::memory_order_acquire));
	CHECK(lowDone.load(std::memory_order_acquire));
	CHECK(lowRanOnLowWorker.load(std::memory_order_acquire));

	tp.wait(lowHandle);
	tp.del(lowHandle);
	tp.del(highHandle);
}

TEST_CASE("Multithreading - Priority overflow does not inline cross-priority work") {
	auto& tp = mt::ThreadPool::get();
	tp.set_max_workers(3, 1);

	constexpr uint32_t LowJobs = 1536;

	std::atomic_bool releaseLowJobs = false;
	std::atomic_bool lowRanOnHighWorker = false;
	std::atomic_uint32_t lowStarted = 0;

	mt::Job highJob;
	highJob.flags = mt::JobCreationFlags::ManualDelete;
	highJob.priority = mt::JobPriority::High;
	highJob.func = []() {};

	const auto highHandle = tp.add(GAIA_MOV(highJob));

	cnt::darr<mt::JobHandle> lowHandles;
	lowHandles.resize(LowJobs);

	GAIA_FOR(LowJobs) {
		mt::Job lowJob;
		lowJob.flags = mt::JobCreationFlags::ManualDelete;
		lowJob.priority = mt::JobPriority::Low;
		lowJob.func = [&]() {
			auto* ctx = mt::detail::tl_workerCtx;
			if (ctx != nullptr && ctx->workerIdx != 0 && ctx->prio == mt::JobPriority::High)
				lowRanOnHighWorker.store(true, std::memory_order_release);

			lowStarted.fetch_add(1, std::memory_order_release);
			while (!releaseLowJobs.load(std::memory_order_acquire))
				std::this_thread::yield();
		};

		lowHandles[i] = tp.add(GAIA_MOV(lowJob));
		tp.dep(highHandle, lowHandles[i]);
		tp.submit(lowHandles[i]);
	}

	tp.submit(highHandle);

	const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
	while (lowStarted.load(std::memory_order_acquire) == 0 && std::chrono::steady_clock::now() < deadline)
		std::this_thread::yield();

	CHECK(lowStarted.load(std::memory_order_acquire) > 0);

	// Give the releasing worker enough time to hit the full low-priority queue path.
	std::this_thread::sleep_for(std::chrono::milliseconds(50));

	CHECK_FALSE(lowRanOnHighWorker.load(std::memory_order_acquire));

	releaseLowJobs.store(true, std::memory_order_release);

	GAIA_EACH(lowHandles) {
		tp.wait(lowHandles[i]);
		tp.del(lowHandles[i]);
	}
	tp.del(highHandle);
}

TEST_CASE("Multithreading - Background jobs are isolated from frame update") {
	auto& tp = mt::ThreadPool::get();
	tp.set_max_workers(2, 2);
	tp.set_background_workers(1);
	CHECK(tp.workers() == 1);
	CHECK(tp.background_workers() == 1);

	std::atomic_bool releaseBackground = false;
	std::atomic_bool backgroundStarted = false;
	std::atomic_bool backgroundDone = false;
	std::atomic_bool backgroundCtxOk = false;
	std::atomic_bool queuedBackgroundRan = false;
	std::atomic_bool queuedBackgroundCtxOk = false;
	std::atomic_bool frameDone = false;
	std::atomic_bool frameCtxOk = false;

	mt::Job backgroundJob;
	backgroundJob.flags = mt::JobCreationFlags::ManualDelete;
	backgroundJob.func = [&]() {
		auto* ctx = mt::detail::tl_workerCtx;
		backgroundCtxOk.store(ctx != nullptr && ctx->background, std::memory_order_release);
		backgroundStarted.store(true, std::memory_order_release);
		while (!releaseBackground.load(std::memory_order_acquire))
			std::this_thread::yield();
		backgroundDone.store(true, std::memory_order_release);
	};

	const auto backgroundHandle = tp.sched_background(GAIA_MOV(backgroundJob));

	const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
	while (!backgroundStarted.load(std::memory_order_acquire) && std::chrono::steady_clock::now() < deadline)
		std::this_thread::yield();

	CHECK(backgroundStarted.load(std::memory_order_acquire));
	CHECK(backgroundCtxOk.load(std::memory_order_acquire));

	mt::Job queuedBackgroundJob;
	queuedBackgroundJob.flags = mt::JobCreationFlags::ManualDelete;
	queuedBackgroundJob.func = [&]() {
		auto* ctx = mt::detail::tl_workerCtx;
		queuedBackgroundCtxOk.store(ctx != nullptr && ctx->background, std::memory_order_release);
		queuedBackgroundRan.store(true, std::memory_order_release);
	};

	const auto queuedBackgroundHandle = tp.sched_background(GAIA_MOV(queuedBackgroundJob));

	mt::Job frameJob;
	frameJob.flags = mt::JobCreationFlags::ManualDelete;
	frameJob.func = [&]() {
		auto* ctx = mt::detail::tl_workerCtx;
		frameCtxOk.store(ctx != nullptr && !ctx->background, std::memory_order_release);
		frameDone.store(true, std::memory_order_release);
	};

	const auto frameHandle = tp.sched(GAIA_MOV(frameJob));
	tp.wait(frameHandle);
	tp.del(frameHandle);

	GAIA_FOR(64) {
		tp.update();
		std::this_thread::yield();
	}

	CHECK(frameDone.load(std::memory_order_acquire));
	CHECK(frameCtxOk.load(std::memory_order_acquire));
	CHECK_FALSE(backgroundDone.load(std::memory_order_acquire));
	CHECK_FALSE(queuedBackgroundRan.load(std::memory_order_acquire));

	releaseBackground.store(true, std::memory_order_release);
	tp.wait(backgroundHandle);
	tp.wait(queuedBackgroundHandle);

	CHECK(backgroundDone.load(std::memory_order_acquire));
	CHECK(queuedBackgroundRan.load(std::memory_order_acquire));
	CHECK(queuedBackgroundCtxOk.load(std::memory_order_acquire));

	tp.del(backgroundHandle);
	tp.del(queuedBackgroundHandle);
	tp.set_background_workers(0);
}

TEST_CASE("Multithreading - Background wait runs without background workers") {
	auto& tp = mt::ThreadPool::get();
	tp.set_max_workers(1, 1);
	tp.set_background_workers(0);

	std::atomic_bool backgroundRan = false;

	mt::Job backgroundJob;
	backgroundJob.flags = mt::JobCreationFlags::ManualDelete;
	backgroundJob.func = [&]() {
		backgroundRan.store(true, std::memory_order_release);
	};

	const auto backgroundHandle = tp.sched_background(GAIA_MOV(backgroundJob));
	GAIA_FOR(16)
	tp.update();

	CHECK_FALSE(backgroundRan.load(std::memory_order_acquire));

	tp.wait(backgroundHandle);
	CHECK(backgroundRan.load(std::memory_order_acquire));
	tp.del(backgroundHandle);
}

TEST_CASE("Multithreading - done polls a background job without waiting") {
	auto& tp = mt::ThreadPool::get();
	tp.set_max_workers(2, 2);
	tp.set_background_workers(1);

	std::atomic_bool releaseBackground = false;
	// Plain memory the job writes: done() must make it visible to the main thread.
	uint32_t result = 0;

	mt::Job backgroundJob;
	backgroundJob.flags = mt::JobCreationFlags::ManualDelete;
	backgroundJob.func = [&]() {
		while (!releaseBackground.load(std::memory_order_acquire))
			std::this_thread::yield();
		result = 42;
	};

	const auto backgroundHandle = tp.sched_background(GAIA_MOV(backgroundJob));
	GAIA_FOR(16) {
		CHECK_FALSE(tp.done(backgroundHandle));
		tp.update();
	}

	releaseBackground.store(true, std::memory_order_release);
	const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
	bool finished = false;
	while (!(finished = tp.done(backgroundHandle)) && std::chrono::steady_clock::now() < deadline)
		std::this_thread::yield();

	CHECK(finished);
	CHECK(result == 42);
	// A finished job stays done until it is deleted.
	CHECK(tp.done(backgroundHandle));

	tp.wait(backgroundHandle);
	tp.del(backgroundHandle);
	tp.set_background_workers(0);
}

TEST_CASE("Multithreading - ScheduleParallel") {
	auto& tp = mt::ThreadPool::get();

	constexpr uint32_t JobCount = 64;
	constexpr uint32_t ItemsPerJob = 5000;
	constexpr uint32_t N = JobCount * ItemsPerJob;

	cnt::darr<uint32_t> arr;
	arr.resize(N);
	GAIA_EACH(arr) arr[i] = 1;

	std::atomic_uint32_t sum1 = 0;

	auto work = [&]() {
		mt::JobParallel j;
		j.func = [&arr, &sum1](const mt::JobArgs& args) {
			sum1 += JobSystemFunc({arr.data() + args.idxStart, args.idxEnd - args.idxStart});
		};

		auto jobHandle = tp.sched_par(GAIA_MOV(j), N, ItemsPerJob);
		tp.wait(jobHandle);
		CHECK(sum1 == N);
	};

	SUBCASE("Max workers") {
		const auto threads = tp.hw_thread_cnt();
		tp.set_max_workers(threads, threads);

		work();
	}
	SUBCASE("0 workers") {
		tp.set_max_workers(0, 0);

		work();
	}
}

TEST_CASE("Multithreading - complete") {
	auto& tp = mt::ThreadPool::get();

	constexpr uint32_t Jobs = 15000;

	cnt::darr<mt::JobHandle> handles;
	cnt::darr<uint32_t> res;

	handles.resize(Jobs);
	res.resize(Jobs);

	std::atomic_uint32_t cnt = 0;

	auto work = [&]() {
		GAIA_EACH(res) res[i] = BadIndex;

		GAIA_FOR(Jobs) {
			mt::Job job;
			job.flags = mt::JobCreationFlags::ManualDelete;
			job.func = [&, i]() {
				res[i] = i;
				++cnt;
			};
			handles[i] = tp.add(GAIA_MOV(job));
		}

		tp.submit(std::span(handles.data(), handles.size()));

		GAIA_FOR(Jobs) {
			tp.wait(handles[i]);
			CHECK(res[i] == i);
			tp.del(handles[i]);
		}

		CHECK(cnt == Jobs);
	};

	SUBCASE("Max workers") {
		const auto threads = tp.hw_thread_cnt();
		tp.set_max_workers(threads, threads);

		work();
	}
	SUBCASE("0 workers") {
		tp.set_max_workers(0, 0);

		work();
	}
}

TEST_CASE("Multithreading - CompleteMany") {
	auto& tp = mt::ThreadPool::get();

	constexpr uint32_t Iters = 15000;

	auto work = [&]() {
		srand(0);
		uint32_t res = BadIndex;

		GAIA_FOR(Iters) {
			mt::Job job0{[&res, i]() {
				res = (i + 1);
			}};
			mt::Job job1{[&res, i]() {
				res *= (i + 1);
			}};
			mt::Job job2{[&res, i]() {
				res /= (i + 1); // we add +1 everywhere to avoid division by zero at i==0
			}};

			const mt::JobHandle jobHandle[] = {tp.add(GAIA_MOV(job0)), tp.add(GAIA_MOV(job1)), tp.add(GAIA_MOV(job2))};

			tp.dep(jobHandle[0], jobHandle[1]);
			tp.dep(jobHandle[1], jobHandle[2]);

			// 2, 0, 1 -> wrong sum
			// Submit jobs in random order to make sure this doesn't work just by accident
			const uint32_t startIdx0 = (uint32_t)rand() % 3;
			const uint32_t startIdx1 = (startIdx0 + 1) % 3;
			const uint32_t startIdx2 = (startIdx0 + 2) % 3;
			tp.submit(jobHandle[startIdx0]);
			tp.submit(jobHandle[startIdx1]);
			tp.submit(jobHandle[startIdx2]);

			tp.wait(jobHandle[2]);

			CHECK(res == (i + 1));
		}
	};

	SUBCASE("Max workers") {
		const auto threads = tp.hw_thread_cnt();
		tp.set_max_workers(threads, threads);

		work();
	}
	SUBCASE("0 workers") {
		tp.set_max_workers(0, 0);

		work();
	}
}

TEST_CASE("Multithreading - wait on a parallel sync job never misses the start of that job") {
	// Regression test for a lost wakeup in ThreadPool::wait(). It mirrors the default ECS parallel query path
	// (ecs/sched.h add_par_def/sched_par_def/sched_wait_def/sched_del_def): a handful of tiny ManualDelete jobs,
	// one func-less sync job depending on them, submit, wait on the sync job, delete. The waiter parks on
	// m_blockedInWorkUntil and is woken only when some job starts executing. The worker that starts the sync job
	// stored its new state and then read m_blockedInWorkUntil without a store-load barrier, so both sides could
	// read stale values and the waiter slept forever with the sync job already Done.
	// The window is a few nanoseconds; the iteration count gives the base revision a hang well inside the run on a
	// 32-thread host. A hang is reported by the watchdog and aborts the test binary.
	auto& tp = mt::ThreadPool::get();
	const auto threads = tp.hw_thread_cnt();
	tp.set_max_workers(threads, threads);

	constexpr uint32_t Iters = LostWakeupIters;
	constexpr uint32_t MaxJobs = 64;

	std::atomic_uint32_t done = 0;
	std::atomic_bool finished = false;
	std::thread watchdog([&]() {
		uint32_t last = 0;
		auto lastChange = std::chrono::steady_clock::now();
		while (!finished.load(std::memory_order_acquire)) {
			std::this_thread::sleep_for(std::chrono::milliseconds(50));
			const auto cur = done.load(std::memory_order_relaxed);
			const auto now = std::chrono::steady_clock::now();
			if (cur != last) {
				last = cur;
				lastChange = now;
				continue;
			}
			if (now - lastChange > std::chrono::seconds(10)) {
				std::fprintf(stderr, "ThreadPool::wait() did not return for 10 s at iteration %u (lost wakeup)\n", cur);
				std::fflush(stderr);
				std::abort();
			}
		}
	});

	std::atomic_uint32_t executed = 0;
	uint32_t expected = 0;
	uint32_t rng = 12345;
	mt::JobHandle handles[MaxJobs + 1];
	GAIA_FOR(Iters) {
		rng = rng * 1664525u + 1013904223u;
		const uint32_t jobs = 1 + ((rng >> 8) % MaxJobs);
		GAIA_FOR_(jobs, j) {
			mt::Job job;
			job.flags = mt::JobCreationFlags::ManualDelete;
			job.func = [&executed]() {
				executed.fetch_add(1, std::memory_order_relaxed);
			};
			handles[j] = tp.add(GAIA_MOV(job));
		}
		mt::Job syncJob;
		syncJob.flags = mt::JobCreationFlags::ManualDelete;
		handles[jobs] = tp.add(GAIA_MOV(syncJob));
		tp.dep(std::span(handles, jobs), handles[jobs]);
		tp.submit(std::span(handles, jobs + 1));
		tp.wait(handles[jobs]);
		GAIA_FOR_(jobs + 1, j) tp.del(handles[j]);
		expected += jobs;
		done.fetch_add(1, std::memory_order_relaxed);
	}

	finished.store(true, std::memory_order_release);
	watchdog.join();
	CHECK(done.load() == Iters);
	CHECK(executed.load() == expected);
}

TEST_CASE("Multithreading - Reset reusable handles") {
	auto& tp = mt::ThreadPool::get();

	constexpr uint32_t Iters = 1024;

	std::atomic_uint32_t stage = 0;
	std::atomic_uint32_t firstCnt = 0;
	std::atomic_uint32_t secondCnt = 0;
	std::atomic_bool ordered = true;

	mt::Job job1;
	job1.flags = mt::JobCreationFlags::ManualDelete;
	job1.func = [&]() {
		firstCnt.fetch_add(1, std::memory_order_relaxed);
		stage.store(1, std::memory_order_release);
	};

	mt::Job job2;
	job2.flags = mt::JobCreationFlags::ManualDelete;
	job2.func = [&]() {
		if (stage.load(std::memory_order_acquire) != 1)
			ordered.store(false, std::memory_order_relaxed);
		secondCnt.fetch_add(1, std::memory_order_relaxed);
	};

	auto handle1 = tp.add(GAIA_MOV(job1));
	auto handle2 = tp.add(GAIA_MOV(job2));
	mt::JobHandle handles[] = {handle1, handle2};

	tp.dep(handle1, handle2);
	GAIA_FOR(Iters) {
		stage.store(0, std::memory_order_relaxed);

		tp.submit(handle2);
		tp.submit(handle1);
		tp.reset(std::span(handles, 2));

		CHECK(ordered.load(std::memory_order_relaxed));
		tp.dep_refresh(handle1, handle2);
	}

	// Final run leaves handles in Done state so they can be deleted.
	stage.store(0, std::memory_order_relaxed);
	tp.submit(handle2);
	tp.submit(handle1);
	tp.wait(handle2);

	CHECK(ordered.load(std::memory_order_relaxed));
	CHECK(firstCnt.load(std::memory_order_relaxed) == Iters + 1);
	CHECK(secondCnt.load(std::memory_order_relaxed) == Iters + 1);

	tp.del(handle1);
	tp.del(handle2);
}

TEST_CASE("Multithreading - Reset reusable handle with multiple dependents") {
	auto& tp = mt::ThreadPool::get();
	tp.set_max_workers(2, 2);

	mt::Job firstJob;
	firstJob.flags = mt::JobCreationFlags::ManualDelete;
	firstJob.func = [] {};

	mt::Job secondJobA;
	secondJobA.flags = mt::JobCreationFlags::ManualDelete;
	secondJobA.func = [] {};

	mt::Job secondJobB;
	secondJobB.flags = mt::JobCreationFlags::ManualDelete;
	secondJobB.func = [] {};

	const auto first = tp.add(GAIA_MOV(firstJob));
	const auto secondA = tp.add(GAIA_MOV(secondJobA));
	const auto secondB = tp.add(GAIA_MOV(secondJobB));
	mt::JobHandle handles[] = {first, secondA, secondB};

	tp.dep(first, secondA);
	tp.dep(first, secondB);

	constexpr uint32_t Iters = 1024;
	GAIA_FOR(Iters) {
		tp.submit(secondA);
		tp.submit(secondB);
		tp.submit(first);
		tp.reset(std::span(handles));
		tp.dep_refresh(first, secondA);
		tp.dep_refresh(first, secondB);
	}

	tp.submit(secondA);
	tp.submit(secondB);
	tp.submit(first);
	tp.wait(secondA);
	tp.wait(secondB);
	tp.wait(first);
	tp.del(first);
	tp.del(secondA);
	tp.del(secondB);
}

TEST_CASE("Multithreading - Schedule job with prerequisite") {
	auto& tp = mt::ThreadPool::get();
	tp.set_max_workers(2, 2);

	std::atomic_uint32_t stage = 0;
	std::atomic_bool ordered = true;

	mt::Job prerequisite;
	prerequisite.flags = mt::JobCreationFlags::ManualDelete;
	prerequisite.func = [&]() {
		stage.store(1, std::memory_order_release);
	};
	const auto prerequisiteHandle = tp.add(GAIA_MOV(prerequisite));

	mt::Job dependent;
	dependent.flags = mt::JobCreationFlags::ManualDelete;
	dependent.func = [&]() {
		if (stage.load(std::memory_order_acquire) != 1)
			ordered.store(false, std::memory_order_release);
	};
	const auto dependentHandle = tp.sched(GAIA_MOV(dependent), prerequisiteHandle);

	tp.submit(prerequisiteHandle);
	tp.wait(dependentHandle);
	tp.wait(prerequisiteHandle);

	CHECK(ordered.load(std::memory_order_acquire));
	tp.del(dependentHandle);
	tp.del(prerequisiteHandle);
}

TEST_CASE("Multithreading - Stale handle does not address reused slot") {
	auto& tp = mt::ThreadPool::get();
	tp.set_max_workers(0, 0);

	mt::Job oldJob;
	oldJob.flags = mt::JobCreationFlags::ManualDelete;
	oldJob.func = [] {};
	const auto stale = tp.sched(GAIA_MOV(oldJob));
	tp.wait(stale);
	tp.del(stale);

	std::atomic_uint32_t calls = 0;
	mt::Job currentJob;
	currentJob.flags = mt::JobCreationFlags::ManualDelete;
	currentJob.func = [&]() {
		calls.fetch_add(1, std::memory_order_relaxed);
	};
	const auto current = tp.add(GAIA_MOV(currentJob));

	CHECK(stale.id() == current.id());
	CHECK(stale.gen() != current.gen());
	tp.submit(stale);
	tp.update();
	CHECK(calls.load(std::memory_order_relaxed) == 0);

	tp.submit(current);
	tp.wait(current);
	CHECK(calls.load(std::memory_order_relaxed) == 1);
	tp.del(current);
}

TEST_CASE("Multithreading - Reset skips a recycled automatic handle") {
	auto& tp = mt::ThreadPool::get();
	tp.set_max_workers(0, 0);
	const auto stale = tp.sched(mt::Job{});
	tp.wait(stale);

	mt::Job replacement;
	replacement.flags = mt::JobCreationFlags::ManualDelete;
	const auto current = tp.sched(GAIA_MOV(replacement));
	tp.wait(current);
	CHECK(stale.id() == current.id());
	CHECK(stale.gen() != current.gen());

	tp.reset(stale);
	CHECK(tp.done(current));
	tp.del(current);
}

TEST_CASE("Multithreading - A main-thread wait wakes when its queue gains work") {
	auto& tp = mt::ThreadPool::get();
	tp.set_max_workers(2, 0);

	mt::Event started;
	mt::Event finishPrerequisite;
	mt::Event prerequisiteReleased;
	mt::Job prerequisite{[&] {
		started.set();
		finishPrerequisite.wait();
		prerequisiteReleased.set();
	}, mt::JobPriority::Low, mt::JobCreationFlags::ManualDelete};
	const auto prerequisiteHandle = tp.add(GAIA_MOV(prerequisite));
	mt::Job target{[] {}, mt::JobPriority::High, mt::JobCreationFlags::ManualDelete};
	const auto targetHandle = tp.add(GAIA_MOV(target));
	tp.dep(prerequisiteHandle, targetHandle);
	tp.submit(targetHandle);
	tp.submit(prerequisiteHandle);
	started.wait();

	std::mutex completionMutex;
	std::condition_variable completion;
	bool returned = false;
	bool neededWake = false;
	std::thread watchdog([&] {
		prerequisiteReleased.wait();
		std::unique_lock lock(completionMutex);
		if (completion.wait_for(lock, std::chrono::seconds(3), [&] { return returned; }))
			return;
		lock.unlock();
		neededWake = true;
		(void)tp.sched(mt::Job{});
	});

	std::thread rel([&]{ std::this_thread::sleep_for(std::chrono::milliseconds(200)); finishPrerequisite.set(); });
	tp.wait(targetHandle);
	rel.join();
	{
		const std::lock_guard lock(completionMutex);
		returned = true;
	}
	completion.notify_one();
	watchdog.join();

	CHECK_FALSE(neededWake);
	tp.wait(prerequisiteHandle);
	tp.del(targetHandle);
	tp.del(prerequisiteHandle);
	tp.set_max_workers(0, 0);
}

TEST_CASE("Allocation arenas retire after first use from a worker TLS destructor") {
	struct LateWorkerEntity {};
	struct LateWorkerAllocation {
		~LateWorkerAllocation() {
			auto& allocator = mem::PagedAllocator<LateWorkerEntity, 64>::get();
			allocator.free(allocator.alloc(0));
		}
	};

	auto& tp = mt::ThreadPool::get();
	tp.set_max_workers(0, 0);
	tp.set_background_workers(1);
	const auto job = tp.sched_background({[] {
		thread_local LateWorkerAllocation late;
		(void)&late;
	}});
	tp.wait(job);
	const auto before = mem::detail::ArenaTestHooks::live();
	tp.set_background_workers(0);
	const auto after = mem::detail::ArenaTestHooks::live();
	CHECK(after.arenas == before.arenas);
	CHECK(after.bytes == before.bytes);
}

TEST_CASE("Multithreading - Delete clear job") {
	auto& tp = mt::ThreadPool::get();
	tp.set_max_workers(0, 0);

	mt::Job job;
	job.flags = mt::JobCreationFlags::ManualDelete;
	const auto handle = tp.add(GAIA_MOV(job));
	tp.del(handle);
}

TEST_CASE("Multithreading - Transfer main thread") {
	auto& tp = mt::ThreadPool::get();
	tp.set_max_workers(2, 2);

	std::atomic_bool ran = false;
	std::thread newMain([&]() {
		tp.make_main_thread();

		mt::Job job{[&]() {
			ran.store(true, std::memory_order_release);
		}};
		const auto handle = tp.sched(GAIA_MOV(job));
		tp.wait(handle);
	});
	newMain.join();

	CHECK(ran.load(std::memory_order_acquire));
	tp.make_main_thread();
}

#if GAIA_SYSTEMS_ENABLED

struct SomeData1 {
	uint32_t val;
};
struct SomeData2 {
	uint32_t val;
};

TEST_CASE("Multithreading - Systems") {
	auto& tp = mt::ThreadPool::get();

	uint32_t data1 = 0;
	uint32_t data2 = 0;
	TestWorld twld;

	constexpr uint32_t Iters = 15000;

	{
		// 10k of SomeData1
		auto e = wld.add();
		wld.add<SomeData1>(e, {0});
		wld.copy_n(e, 9999);

		// 10k of SomeData1, SomeData2
		auto e2 = wld.add();
		wld.add<SomeData1>(e2, {0});
		wld.add<SomeData2>(e2, {0});
		wld.copy_n(e2, 9999);
	}

	auto sys1 = wld.system()
									.name("sys1")
									.all<SomeData1>()
									.all<SomeData2>() //
									.on_each([&](SomeData1, SomeData2) {
										++data1;
										++data2;
									});
	auto sys2 = wld.system()
									.name("sys2")
									.all<SomeData1>() //
									.on_each([&](SomeData1) {
										++data1;
									});

	auto handle1 = sys1.job_handle();
	auto handle2 = sys2.job_handle();

	tp.dep(handle1, handle2);
	GAIA_FOR(Iters - 1) {
		tp.submit(handle2);
		tp.submit(handle1);
		tp.wait(handle2);
		GAIA_ASSERT(data1 == 30000);
		GAIA_ASSERT(data2 == 10000);

		data1 = 0;
		data2 = 0;
		tp.reset_state(handle1);
		tp.reset_state(handle2);
		tp.dep_refresh(handle1, handle2);
	}
	{
		tp.submit(handle2);
		tp.submit(handle1);
		tp.wait(handle2);
		GAIA_ASSERT(data1 == 30000);
		GAIA_ASSERT(data2 == 10000);
	}
}

TEST_CASE("Multithreading - System_ move copy relocation and unsubmitted job_handle") {
	static_assert(std::is_copy_constructible_v<ecs::System_>);
	static_assert(std::is_copy_assignable_v<ecs::System_>);
	static_assert(std::is_move_constructible_v<ecs::System_>);
	static_assert(std::is_move_assignable_v<ecs::System_>);

	struct RelocTag {};
	struct Payload {
		uint32_t value = 0;
	};

	auto& tp = mt::ThreadPool::get();

	// Part 1: relocating systems via swap-erase, enable/disable swap, and chunk migration
	// after job_handle() has been acquired must not UAF `this` or double-delete jobHandle.
	{
		TestWorld twld;

		const auto target = wld.add();
		wld.add<Payload>(target, {1U});

		uint32_t ran1 = 0;
		uint32_t ran2 = 0;
		uint32_t ran3 = 0;
		uint32_t ran4 = 0;

		auto sys1 = wld.system().name("reloc1").all<Payload>().on_each([&](Payload) {
			++ran1;
		});
		auto sys2 = wld.system().name("reloc2").all<Payload>().on_each([&](Payload) {
			++ran2;
		});
		auto sys3 = wld.system().name("reloc3").all<Payload>().on_each([&](Payload) {
			++ran3;
		});
		auto sys4 = wld.system().name("reloc4").all<Payload>().on_each([&](Payload) {
			++ran4;
		});

		auto h2 = sys2.job_handle();
		auto h3 = sys3.job_handle();
		auto h4 = sys4.job_handle();

		// Swap-erase relocates sys4 into sys1's row inside the same chunk.
		wld.del(sys1.entity());
		// Disable/enable swaps rows inside the chunk via swap_chunk_entities().
		wld.enable(sys3.entity(), false);
		wld.enable(sys3.entity(), true);
		// Adding a tag moves sys2 across chunks via move_foreign_entity_data().
		wld.add<RelocTag>(sys2.entity());

		// Copying a system entity leaves the copy with JobNull so destroying it does not free h2.
		const auto sys2Copy = wld.copy(sys2.entity());
		wld.del(sys2Copy);

		tp.dep(h2, h3);
		tp.dep(h3, h4);
		tp.submit(h4);
		tp.submit(h3);
		tp.submit(h2);
		tp.wait(h4);

		CHECK(ran1 == 0U);
		CHECK(ran2 == 1U);
		CHECK(ran3 == 1U);
		CHECK(ran4 == 1U);
	}

	// Part 2: direct System_ copy/move semantics clear/transfer jobHandle safely.
	{
		TestWorld twld;
		const auto target = wld.add();
		wld.add<Payload>(target, {1U});

		uint32_t directRuns = 0;
		auto sys = wld.system().all<Payload>().on_each([&](Payload) {
			++directRuns;
		});
		const auto handle = sys.job_handle();

		ecs::System_& liveSys = wld.acc_mut(sys.entity()).smut<ecs::System_>();
		{
			ecs::System_ copied(liveSys);
			CHECK(copied.jobHandle == (mt::JobHandle)mt::JobNull_t{});
			ecs::System_ assigned;
			assigned = liveSys;
			CHECK(assigned.jobHandle == (mt::JobHandle)mt::JobNull_t{});
			// Intentional self-assignment coverage.
			ecs::System_& selfRef = assigned;
			assigned = selfRef;
		}
		CHECK(liveSys.jobHandle == handle);

		tp.submit(handle);
		tp.wait(handle);
		CHECK(directRuns == 1U);
	}

	// Part 3: job_handle() acquired and never submitted (or reset via reset_state) tears down cleanly
	// in both explicit wld.del() and World::~World() -> systems_done() / ~System_().
	{
		TestWorld twld;
		const auto target = wld.add();
		wld.add<Payload>(target, {1U});

		uint32_t resetRuns = 0;
		auto sysUnsubDel = wld.system().all<Payload>().on_each([](Payload) {});
		auto sysUnsubTeardown = wld.system().all<Payload>().on_each([](Payload) {});
		auto sysReset = wld.system().all<Payload>().on_each([&](Payload) {
			++resetRuns;
		});

		(void)sysUnsubDel.job_handle();
		(void)sysUnsubTeardown.job_handle();
		const auto hReset = sysReset.job_handle();

		tp.submit(hReset);
		tp.wait(hReset);
		CHECK(resetRuns == 1U);
		tp.reset_state(hReset);

		wld.del(sysUnsubDel.entity());
		// sysUnsubTeardown and sysReset stay alive until twld teardown (systems_done + chunk dtor).
	}

	// Part 4: teardown waits for an in-flight job_handle() on a disabled system before m_systems.teardown().
	{
		tp.set_max_workers(2, 2);
		std::atomic_bool started{false};
		std::atomic_bool release{false};
		std::atomic_uint32_t completed{0};
		std::thread releaser;

		{
			TestWorld twld;
			const auto target = wld.add();
			wld.add<Payload>(target, {7U});

			auto sys = wld.system().all<Payload>().on_each([&](Payload) {
				started.store(true, std::memory_order_release);
				while (!release.load(std::memory_order_acquire))
					std::this_thread::yield();
				completed.fetch_add(1, std::memory_order_release);
			});

			const auto handle = sys.job_handle();
			wld.enable(sys.entity(), false);
			tp.submit(handle);

			while (!started.load(std::memory_order_acquire))
				std::this_thread::yield();

			// Release the worker shortly after ~World() enters teardown()/systems_done().
			releaser = std::thread([&]() {
				std::this_thread::sleep_for(std::chrono::milliseconds(5));
				release.store(true, std::memory_order_release);
			});
		}

		if (releaser.joinable())
			releaser.join();
		CHECK(completed.load(std::memory_order_acquire) == 1U);
	}
}

#endif

TEST_CASE("Multithreading - Reset handles missing TLS worker context") {
	auto& tp = mt::ThreadPool::get();

	// Keep this deterministic regardless of previous tests.
	tp.set_max_workers(2, 2);
	CHECK(tp.workers() == 1);

	// Simulate shutdown from a thread that has no TLS worker context bound.
	mt::detail::tl_workerCtx = nullptr;

	// set_max_workers() calls reset() internally, which used to dereference null TLS context.
	tp.set_max_workers(2, 2);
	CHECK(tp.workers() == 1);
}

TEST_CASE("Multithreading - Update auto-delete job") {
	auto& tp = mt::ThreadPool::get();
	tp.set_max_workers(0, 0);
	CHECK(tp.workers() == 0);

	std::atomic_uint32_t executed = 0;

	// update() drives main_thread_tick() and must not double-delete auto jobs.
	constexpr uint32_t Iters = 1024;
	GAIA_FOR(Iters) {
		mt::Job job;
		job.func = [&]() {
			executed.fetch_add(1, std::memory_order_relaxed);
		};

		const auto handle = tp.add(GAIA_MOV(job));
		tp.submit(handle);
		tp.update();
	}

	CHECK(executed.load(std::memory_order_relaxed) == Iters);
}

TEST_CASE("Multithreading - Update auto-delete with workers") {
	auto& tp = mt::ThreadPool::get();
	tp.set_max_workers(2, 2);
	CHECK(tp.workers() == 1);

	constexpr uint32_t Jobs = 2048;
	std::atomic_uint32_t executed = 0;

	cnt::darr<mt::JobHandle> handles;
	handles.resize(Jobs);

	GAIA_FOR(Jobs) {
		mt::Job job;
		job.func = [&]() {
			executed.fetch_add(1, std::memory_order_relaxed);
		};
		handles[i] = tp.add(GAIA_MOV(job));
	}

	mt::Job sync;
	sync.flags = mt::JobCreationFlags::ManualDelete;
	const auto syncHandle = tp.add(GAIA_MOV(sync));
	tp.dep(std::span(handles.data(), handles.size()), syncHandle);

	tp.submit(syncHandle);
	tp.submit(std::span(handles.data(), handles.size()));

	// Keep ticking from the main thread while worker threads are active.
	// This exercises the same path that previously double-deleted auto jobs.
	while (executed.load(std::memory_order_relaxed) < Jobs) {
		tp.update();
	}

	tp.wait(syncHandle);
	tp.del(syncHandle);
	CHECK(executed.load(std::memory_order_relaxed) == Jobs);
}
namespace {

	//! State shared with the ThreadPool test hook used by the job completion ordering test.
	struct FinalizeStall {
		inline static mt::JobHandle sync = mt::JobNull;
		inline static std::thread::id mainThread{};
		inline static std::atomic_bool claimed{false};
		inline static std::atomic_bool waitReturned{false};
		inline static std::atomic_bool sawEarlyReturn{false};
		inline static std::atomic_bool done{false};

		//! Stalls the first child finishing on a worker thread right before it publishes Done,
		//! then records whether the main thread already returned from waiting on the sync job.
		static void hook(mt::JobHandle jobHandle) {
			if (jobHandle == sync || std::this_thread::get_id() == mainThread)
				return;
			if (claimed.exchange(true))
				return;

			std::this_thread::sleep_for(std::chrono::milliseconds(50));
			sawEarlyReturn = waitReturned.load();
			done = true;
		}
	};
} // namespace

TEST_CASE("Multithreading - A job is done before its dependents can complete") {
	// Mirrors a parallel ECS system: children feed one sync job, and the caller deletes every child as soon
	// as the sync job is done. A child used to signal the sync job before publishing its own Done state, so
	// the sync job could complete while a child was still finishing. The caller then deleted a running job.
	auto& tp = mt::ThreadPool::get();
	const auto threads = tp.hw_thread_cnt();
	tp.set_max_workers(threads, threads);
	// The stalled child must run on a worker thread
	CHECK(tp.workers() > 0);
	if (tp.workers() == 0)
		return;

	constexpr uint32_t Children = 16;
	mt::JobHandle handles[Children + 1];
	for (uint32_t i = 0; i < Children; ++i) {
		mt::Job job;
		job.flags = mt::JobCreationFlags::ManualDelete;
		job.func = []() {};
		handles[i] = tp.add(GAIA_MOV(job));
	}
	mt::Job sync;
	sync.flags = mt::JobCreationFlags::ManualDelete;
	handles[Children] = tp.add(GAIA_MOV(sync));
	tp.dep(std::span(handles, Children), handles[Children]);

	FinalizeStall::sync = handles[Children];
	FinalizeStall::mainThread = std::this_thread::get_id();
	mt::ThreadPool::s_testBeforeFinalize = &FinalizeStall::hook;

	tp.submit(std::span(handles, Children + 1));
	// wait() lets the main thread run children too, and it could run all of them before any worker does.
	// Only start waiting once a worker is stalled right before publishing a child's Done state.
	while (!FinalizeStall::claimed)
		std::this_thread::yield();
	tp.wait(handles[Children]);
	FinalizeStall::waitReturned = true;
	while (!FinalizeStall::done)
		std::this_thread::yield();

	mt::ThreadPool::s_testBeforeFinalize = nullptr;
	CHECK(FinalizeStall::claimed);
	CHECK_FALSE(FinalizeStall::sawEarlyReturn);

	for (auto handle: handles)
		tp.del(handle);
}

TEST_CASE("Multithreading - Handle reuse mixed delete modes") {
	auto& tp = mt::ThreadPool::get();
	tp.set_max_workers(2, 2);
	CHECK(tp.workers() == 1);

	std::atomic_uint32_t autoCnt = 0;
	std::atomic_uint32_t manualCnt = 0;

	constexpr uint32_t Iters = 4096;
	GAIA_FOR(Iters) {
		mt::Job autoJob;
		autoJob.func = [&]() {
			autoCnt.fetch_add(1, std::memory_order_relaxed);
		};

		mt::Job manualJob;
		manualJob.flags = mt::JobCreationFlags::ManualDelete;
		manualJob.func = [&]() {
			manualCnt.fetch_add(1, std::memory_order_relaxed);
		};

		const auto autoHandle = tp.add(GAIA_MOV(autoJob));
		const auto manualHandle = tp.add(GAIA_MOV(manualJob));

		tp.submit(autoHandle);
		tp.submit(manualHandle);
		tp.wait(manualHandle);
		tp.del(manualHandle);

		if ((i & 7) == 0)
			tp.update();
	}

	// Drain any remaining auto jobs.
	while (autoCnt.load(std::memory_order_relaxed) < Iters)
		tp.update();

	CHECK(autoCnt.load(std::memory_order_relaxed) == Iters);
	CHECK(manualCnt.load(std::memory_order_relaxed) == Iters);
}

#if GAIA_ASSERT_ENABLED && GAIA_ECS_TEST_HOOKS
// Query::each() always takes the per-World structural lock. Two threads calling
// each() on one World, even for disjoint pre-warmed queries, overlap that lock.
// TEST_HOOKS counts instead of aborting so the suite can assert the detector.
TEST_CASE("ECS - World lock detects concurrent multi-thread use") {
	TestWorld twld;
	const auto before = wld.test_lock_violations();

	ecs::lock(wld);
	ecs::lock(wld);
	ecs::unlock(wld);
	ecs::unlock(wld);
	CHECK(wld.test_lock_violations() == before);

	std::atomic<bool> entered{false};
	std::atomic<bool> release{false};

	std::thread holder([&] {
		ecs::lock(wld);
		entered.store(true, std::memory_order_release);
		while (!release.load(std::memory_order_acquire)) {
		}
		ecs::unlock(wld);
	});

	while (!entered.load(std::memory_order_acquire)) {
	}
	ecs::lock(wld);
	ecs::unlock(wld);

	release.store(true, std::memory_order_release);
	holder.join();

	CHECK(wld.test_lock_violations() > before);
}
#endif

//! Two external scheduler jobs can own the same local slot without sharing deferred queues.
struct ConcurrentQuerySched {
	ecs::SchedTaskDesc tasks[2]{};
	ecs::SchedParDesc desc[2]{};
	static ecs::SchedToken add_task(void* ctx, const ecs::SchedTaskDesc* d) {
		auto& self = *(ConcurrentQuerySched*)ctx;
		const auto idx = self.count++;
		self.tasks[idx] = *d;
		ecs::SchedToken token{};
		token.value[0] = idx + 1;
		return token;
	}
	std::thread threads[2];
	uint32_t count = 0;
	static ecs::SchedToken add(void* ctx, const ecs::SchedParDesc* d) {
		auto& self = *(ConcurrentQuerySched*)ctx;
		const auto idx = self.count++;
		self.desc[idx] = *d;
		ecs::SchedToken token{};
		token.value[0] = idx + 1;
		return token;
	}
	static void submit(void* ctx, ecs::SchedToken token) {
		auto& self = *(ConcurrentQuerySched*)ctx;
		const auto idx = token.value[0] - 1;
		self.threads[idx] = std::thread([&self, idx] {
			if (self.tasks[idx].invoke != nullptr) {
				auto& d = self.tasks[idx];
				d.invoke(d.pCtx);
				return;
			}
			auto& d = self.desc[idx];
			GAIA_FOR(d.itemCount) d.invoke(d.pCtx, i, i + 1);
		});
	}
	static void wait(void* ctx, ecs::SchedToken token) {
		auto& thread = ((ConcurrentQuerySched*)ctx)->threads[token.value[0] - 1];
		if (thread.joinable())
			thread.join();
	}
	static void del(void*, ecs::SchedToken) {}
	ecs::Sched sched() {
		ecs::Sched s{};
		s.pCtx = this;
		s.add = add_task;
		s.add_par = add;
		s.submit = submit;
		s.wait = wait;
		s.del = del;
		return s;
	}
};

#if GAIA_OBSERVERS_ENABLED
TEST_CASE("ECS - Unscoped sibling OnSet waits for gated writes to join") {
	ecs::QueryExecType mode = ecs::QueryExecType::Default;
	SUBCASE("default") {}
	SUBCASE("parallel") {
		mode = ecs::QueryExecType::Parallel;
	}
	ecs::World world;
	ConcurrentQuerySched scheduler;
	world.set_sched(scheduler.sched());
	const auto entity = world.add();
	world.add<Position>(entity, {0, 0, 0});
	world.add<Acceleration>(entity, {0, 0, 0});
	auto qa = world.query().all<Position&>();
	auto qb = world.query().all<Acceleration&>();
	uint32_t notifications = 0;
	float observedY = -1;
	world.observer().event(ecs::ObserverEvent::OnSet).all<Position>().on_each([&](const Position&) {
		++notifications;
		observedY = world.get<Acceleration>(entity).x;
	});
	std::atomic_bool enteredB{false};
	std::atomic_bool releaseB{false};
	auto ja = qa.job(
			[&](Position& value) {
				while (!enteredB.load())
					std::this_thread::yield();
				value.x = 1;
			},
			mode);
	auto jb = qb.job(
			[&](Acceleration& value) {
				enteredB.store(true);
				while (!releaseB.load())
					std::this_thread::yield();
				value.x = 2;
			},
			mode);
	CHECK(ja.valid());
	CHECK(jb.valid());
	if (!ja.valid() || !jb.valid())
		return;
	ja.submit();
	jb.submit();
	ja.wait();
	// B cannot write until this check completes, so even the RED observer read is race-free.
	CHECK(notifications == 0);
	// Always release B after a failed CHECK, before joining or destroying either job.
	releaseB.store(true);
	jb.wait();
	CHECK(notifications == 1);
	CHECK(observedY == 2);
	CHECK(world.get<Position>(entity).x == 1);
	CHECK(world.get<Acceleration>(entity).x == 2);
}
#endif

TEST_CASE("ECS - Prepared jobs own deterministic command buffers") {
	ecs::World world;
	(void)world.add<ExternalExecProbeComp>();
	const auto a = world.add();
	world.add<Position>(a, {0, 0, 0});
	const auto b = world.add();
	world.add<Acceleration>(b, {0, 0, 0});
	auto qa = world.query().all<Position>();
	auto qb = world.query().all<Acceleration>();
	for (uint32_t repeat = 0; repeat < 8; ++repeat) {
		ConcurrentQuerySched scheduler;
		world.set_sched(scheduler.sched());
		ecs::CommandBufferST* buffers[2]{};
		std::atomic_uint32_t entered{0};
		auto record = [&](ecs::Iter& it, uint32_t index) {
			buffers[index] = &it.cmd_buffer_st();
			entered.fetch_add(1);
			while (entered.load() != 2)
				std::this_thread::yield();
			// Avoid racing the old shared buffer while establishing the regression.
			if (buffers[0] == buffers[1])
				return;
			buffers[index]->add<ExternalExecProbeComp>(a, {index + 1});
		};
		ecs::QueryJobScope batch(world);
		auto ja = qa.job([&](ecs::Iter& it) {
			record(it, 0);
		});
		auto jb = qb.job([&](ecs::Iter& it) {
			record(it, 1);
		});
		ja.submit();
		jb.submit();
		jb.wait();
		ja.wait();
		CHECK(buffers[0] != buffers[1]);
		CHECK(batch.finish());
		CHECK(world.has<ExternalExecProbeComp>(a));
		if (world.has<ExternalExecProbeComp>(a)) {
			CHECK(world.get<ExternalExecProbeComp>(a).value == 2);
			world.del<ExternalExecProbeComp>(a);
		}
	}
}

TEST_CASE("ECS - Prepared commands wait for structural protection") {
	ecs::World world;
	(void)world.add<ExternalExecProbeComp>();
	const auto entity = world.add();
	world.add<Position>(entity, {0, 0, 0});
	auto query = world.query().all<Position>();
	auto blockerQuery = world.query().all<Position>();
	auto job = query.job([&](ecs::Iter& it) {
		it.cmd_buffer_st().add<ExternalExecProbeComp>(entity, {9});
	});
	auto blocker = blockerQuery.job([](const Position&) {});
	job.submit();
	job.wait();
	CHECK_FALSE(world.has<ExternalExecProbeComp>(entity));
	blocker.del();
	CHECK(world.has<ExternalExecProbeComp>(entity));
	if (world.has<ExternalExecProbeComp>(entity))
		CHECK(world.get<ExternalExecProbeComp>(entity).value == 9);
}

TEST_CASE("ECS - Prepared query jobs overlap and reuse cleared effects") {
	bool sharedChunk = false;
	SUBCASE("separate chunks") {}
	SUBCASE("disjoint components in one chunk") {
		sharedChunk = true;
	}
	ecs::World world;
	const auto a = world.add();
	world.add<Position>(a, {0, 0, 0});
	const auto b = sharedChunk ? a : world.add();
	world.add<Acceleration>(b, {0, 0, 0});
	auto qa = world.query().all<Position&>();
	auto qb = world.query().all<Acceleration&>();
	uint32_t notifications = 0;
#if GAIA_OBSERVERS_ENABLED
	world.observer().event(ecs::ObserverEvent::OnSet).all<Position>().on_each([&](const Position&) {
		++notifications;
	});
	world.observer().event(ecs::ObserverEvent::OnSet).all<Acceleration>().on_each([&](const Acceleration&) {
		++notifications;
	});
#endif
	GAIA_FOR(20) {
		ConcurrentQuerySched scheduler;
		const auto mode = (i & 1) == 0 ? ecs::QueryExecType::Default : ecs::QueryExecType::Parallel;
		world.set_sched(scheduler.sched());
		std::atomic_uint32_t entered{0};
		auto barrier = [&] {
			entered.fetch_add(1);
			while (entered.load() != 2)
				std::this_thread::yield();
		};
		ecs::QueryJobScope batch(world);
		auto ja = qa.job(
				[&](Position& value) {
					barrier();
					++value.x;
				},
				mode);
		auto jb = qb.job(
				[&](ecs::Iter& it) {
					barrier();
					auto values = it.view_mut<Acceleration>();
					for (uint32_t row = 0; row < it.entity_rows().size(); ++row)
						++values[row].x;
				},
				mode);
		CHECK(ja.valid());
		CHECK(jb.valid());
		if (!ja.valid() || !jb.valid())
			return;
		ja.submit();
		jb.submit();
		ja.wait();
		jb.wait();
		CHECK(notifications == (GAIA_OBSERVERS_ENABLED ? i * 2 : 0));
		CHECK(batch.finish());
#if GAIA_OBSERVERS_ENABLED
		CHECK(notifications == (i + 1) * 2);
#endif
	}
	CHECK(world.get<Position>(a).x == 20);
	CHECK(world.get<Acceleration>(b).x == 20);
}

TEST_CASE("ECS - Cancelling an unsubmitted prepared job releases retained effects") {
	ecs::World world;
	ConcurrentQuerySched scheduler;
	world.set_sched(scheduler.sched());
	const auto a = world.add();
	world.add<Position>(a, {1, 0, 0});
	const auto b = world.add();
	world.add<Acceleration>(b, {1, 0, 0});
	auto qa = world.query().all<Position&>();
	auto qb = world.query().all<Acceleration&>();
	uint32_t notifications = 0;
#if GAIA_OBSERVERS_ENABLED
	world.observer().event(ecs::ObserverEvent::OnSet).all<Position>().on_each([&](const Position&) {
		++notifications;
	});
#endif
	ecs::QueryJobScope batch(world);
	bool cancelledRan = false;
	auto ja = qa.job(
			[](Position& value) {
				value.x = 2;
			},
			ecs::QueryExecType::Parallel);
	auto jb = qb.job(
			[&](Acceleration&) {
				cancelledRan = true;
			},
			ecs::QueryExecType::Parallel);
	CHECK(ja.valid());
	CHECK(jb.valid());
	ja.submit();
	ja.wait();
	CHECK(notifications == 0);
	CHECK_FALSE(batch.finish());
	jb.del();
	CHECK(notifications == 0);
	CHECK(batch.finish());
	CHECK_FALSE(cancelledRan);
#if GAIA_OBSERVERS_ENABLED
	CHECK(notifications == 1);
#endif
	// Cancellation must release the structural lock as well as the retained queues.
	world.add<Acceleration>(a, {3, 0, 0});
	CHECK(world.get<Position>(a).x == 2);
	CHECK(world.get<Acceleration>(a).x == 3);
	CHECK(world.get<Acceleration>(b).x == 1);
}

TEST_CASE("ECS - Concurrent query jobs own deferred effects until their batch finishes") {
	ecs::World world;
	ConcurrentQuerySched scheduler;
	world.set_sched(scheduler.sched());
	constexpr uint32_t Count = 2000;
	GAIA_FOR(Count) {
		if (i < Count / 2) {
			auto a = world.add();
			world.add<Position>(a, {float(i), 0, 0});
		}
		auto b = world.add();
		world.add<Acceleration>(b, {float(i), 0, 0});
	}
	auto qa = world.query().all<Position&>();
	auto qb = world.query().all<Acceleration&>();
	const auto sortPos = [](const ecs::World&, const void* a, const void* b) {
		return (((const Position*)a)->x > ((const Position*)b)->x) ? 1 : -1;
	};
	const auto sortAcc = [](const ecs::World&, const void* a, const void* b) {
		return (((const Acceleration*)a)->x > ((const Acceleration*)b)->x) ? 1 : -1;
	};
	auto sortedA = world.query().all<Position>().sort_by<Position>(sortPos);
	auto sortedB = world.query().all<Acceleration>().sort_by<Acceleration>(sortAcc);
	sortedA.each([](const Position&) {});
	sortedB.each([](const Acceleration&) {});
	uint32_t notifications = 0;
#if GAIA_OBSERVERS_ENABLED
	const auto caller = std::this_thread::get_id();
	world.observer().event(ecs::ObserverEvent::OnSet).all<Position>().on_each([&](const Position&) {
		CHECK(std::this_thread::get_id() == caller);
		// The first prepared query delivers before the second even when waits are reversed.
		CHECK(notifications < Count / 2);
		++notifications;
	});
	world.observer().event(ecs::ObserverEvent::OnSet).all<Acceleration>().on_each([&](const Acceleration&) {
		CHECK(std::this_thread::get_id() == caller);
		CHECK(notifications >= Count / 2);
		++notifications;
	});
#endif
	bool staggered = true;
	bool reverseWait = false;
	SUBCASE("Sibling cleanup while another callback is running") {}
	SUBCASE("Overlapping deferred writes") {
		staggered = false;
	}
	SUBCASE("Reverse completion order") {
		staggered = false;
		reverseWait = true;
	}
	std::atomic_uint32_t entered{0};
	std::atomic_bool releaseB{!staggered};
	bool firstA = true, firstB = true;
	ecs::QueryJobScope batch(world);
	auto ja = qa.job(
			[&](Position& p) {
				if (firstA) {
					firstA = false;
					entered.fetch_add(1);
					while (entered.load() != 2)
						std::this_thread::yield();
				}
				p.x = -p.x;
			},
			ecs::QueryExecType::Parallel);
	auto jb = qb.job(
			[&](ecs::Iter& it) {
				if (firstB) {
					firstB = false;
					entered.fetch_add(1);
					while (entered.load() != 2)
						std::this_thread::yield();
				}
				auto values = it.view_mut<Acceleration>(0);
				GAIA_FOR(it.size()) values[i].x = -values[i].x;
				// Hold the final batch alive while the coordinator cleans up its sibling.
				if (it.entity_rows().size() != 0)
					while (!releaseB.load())
						std::this_thread::yield();
			},
			ecs::QueryExecType::Parallel);
	ja.submit();
	jb.submit();
	if (reverseWait)
		jb.wait();
	ja.wait();
	if (staggered)
		CHECK(notifications == 0);
	releaseB.store(true);
	jb.wait();
	CHECK(notifications == 0);
	CHECK(batch.finish());
#if GAIA_OBSERVERS_ENABLED
	CHECK(notifications == Count + Count / 2);
#endif
	float prev = -float(Count);
	uint32_t rows = 0;
	sortedA.each([&](const Position& p) {
		CHECK(p.x >= prev);
		prev = p.x;
		++rows;
	});
	CHECK(rows == Count / 2);
	prev = -float(Count);
	rows = 0;
	sortedB.each([&](const Acceleration& p) {
		CHECK(p.x >= prev);
		prev = p.x;
		++rows;
	});
	CHECK(rows == Count);
}

#include "test_query_job_batch_owned.inl"
#include "test_query_job_bindings.inl"
#include "test_query_jobs_refactor.inl"
#include "test_system_job_batch.inl"

//! Job capture that counts its own destruction. A moved-from instance does not count, so the counter tells how
//! many captures were actually destroyed.
struct JobCaptureProbe {
	std::atomic_uint32_t* pDtors = nullptr;

	explicit JobCaptureProbe(std::atomic_uint32_t& dtors): pDtors(&dtors) {}
	JobCaptureProbe(JobCaptureProbe&& other) noexcept: pDtors(other.pDtors) {
		other.pDtors = nullptr;
	}
	JobCaptureProbe(const JobCaptureProbe&) = delete;
	JobCaptureProbe& operator=(const JobCaptureProbe&) = delete;
	JobCaptureProbe& operator=(JobCaptureProbe&&) = delete;
	~JobCaptureProbe() {
		if (pDtors != nullptr)
			pDtors->fetch_add(1, std::memory_order_relaxed);
	}
};

//! Payload that pushes a job callable past the inline storage.
struct JobLargeCapture {
	uint8_t bytes[64]{};
};

//! Job capture whose destructor deletes another job.
struct JobDeletingCapture {
	mt::JobHandle other = mt::JobNull;

	explicit JobDeletingCapture(mt::JobHandle handle): other(handle) {}
	JobDeletingCapture(JobDeletingCapture&& rhs) noexcept: other(rhs.other) {
		rhs.other = mt::JobNull;
	}
	JobDeletingCapture(const JobDeletingCapture&) = delete;
	JobDeletingCapture& operator=(const JobDeletingCapture&) = delete;
	JobDeletingCapture& operator=(JobDeletingCapture&&) = delete;
	~JobDeletingCapture() {
		if (other != mt::JobNull)
			mt::ThreadPool::get().del(other);
	}
};

TEST_CASE("Multithreading - Job callables store small callables inline") {
	std::atomic_uint32_t dtors = 0;
	uint32_t calls = 0;

	auto small = [&calls]() {
		++calls;
	};
	auto large = [probe = JobCaptureProbe(dtors), payload = JobLargeCapture{}, &calls]() {
		calls += 1U + (uint32_t)payload.bytes[0];
	};
	static_assert(mt::JobFunc::stores_inline<decltype(small)>());
	static_assert(!mt::JobFunc::stores_inline<decltype(large)>());

	mt::JobFunc smallFunc = small;
	smallFunc();
	CHECK(calls == 1);

	{
		mt::JobFunc largeFunc = GAIA_MOV(large);
		mt::JobFunc moved = GAIA_MOV(largeFunc);
		CHECK_FALSE((bool)largeFunc);
		CHECK((bool)moved);
		moved();
		CHECK(calls == 2);
		CHECK(dtors.load(std::memory_order_relaxed) == 0);

		moved.reset();
		CHECK_FALSE((bool)moved);
		CHECK(dtors.load(std::memory_order_relaxed) == 1);
	}
	CHECK(dtors.load(std::memory_order_relaxed) == 1);

	mt::JobArgsFunc argsFunc = [&calls](const mt::JobArgs& args) {
		calls += args.idxEnd - args.idxStart;
	};
	argsFunc(mt::JobArgs{3, 8});
	CHECK(calls == 7);

	// finish() ends the callable's lifetime. Heap storage stays, and can still be moved, until reset() releases it.
	{
		std::atomic_uint32_t finished = 0;
		mt::JobFunc heapFunc = [probe = JobCaptureProbe(finished), payload = JobLargeCapture{}]() {
			(void)payload;
		};
		heapFunc.finish();
		CHECK(finished.load(std::memory_order_relaxed) == 1);
		CHECK((bool)heapFunc);

		mt::JobFunc moved = GAIA_MOV(heapFunc);
		CHECK_FALSE((bool)heapFunc);
		CHECK((bool)moved);
		moved.reset();
		CHECK_FALSE((bool)moved);
		CHECK(finished.load(std::memory_order_relaxed) == 1);

		mt::JobFunc inlineFunc = [probe = JobCaptureProbe(finished)]() {};
		inlineFunc.finish();
		CHECK(finished.load(std::memory_order_relaxed) == 2);
		CHECK_FALSE((bool)inlineFunc);
	}
}

TEST_CASE("Multithreading - Auto-deleted job destroys its captures before it is done") {
	auto& tp = mt::ThreadPool::get();
	tp.set_max_workers(2, 2);

	for (uint32_t storage = 0; storage < 2; ++storage) {
		CAPTURE(storage);

		std::atomic_uint32_t dtors = 0;
		std::atomic_uint32_t ran = 0;
		std::atomic_uint32_t dtorsSeenByDependent = UINT32_MAX;

		mt::Job job;
		if (storage == 0) {
			auto func = [probe = JobCaptureProbe(dtors), &ran]() {
				ran.fetch_add(1, std::memory_order_relaxed);
			};
			static_assert(mt::JobFunc::stores_inline<decltype(func)>());
			job.func = GAIA_MOV(func);
		} else {
			auto func = [probe = JobCaptureProbe(dtors), payload = JobLargeCapture{}, &ran]() {
				ran.fetch_add(1U + (uint32_t)payload.bytes[0], std::memory_order_relaxed);
			};
			static_assert(!mt::JobFunc::stores_inline<decltype(func)>());
			job.func = GAIA_MOV(func);
		}

		// The dependent runs only after the auto-deleted job is done, so it must already see the captures destroyed.
		mt::Job dependent;
		dependent.flags = mt::JobCreationFlags::ManualDelete;
		dependent.func = [&]() {
			dtorsSeenByDependent.store(dtors.load(std::memory_order_relaxed), std::memory_order_relaxed);
		};

		const auto handle = tp.add(GAIA_MOV(job));
		const auto dependentHandle = tp.add(GAIA_MOV(dependent));
		tp.dep(handle, dependentHandle);
		tp.submit(dependentHandle);
		tp.submit(handle);
		tp.wait(dependentHandle);

		CHECK(ran.load(std::memory_order_relaxed) == 1);
		CHECK(dtorsSeenByDependent.load(std::memory_order_relaxed) == 1);
		CHECK(dtors.load(std::memory_order_relaxed) == 1);
		tp.del(dependentHandle);
	}
}

TEST_CASE("Multithreading - ManualDelete job keeps its callable until deleted") {
	auto& tp = mt::ThreadPool::get();
	tp.set_max_workers(2, 2);

	std::atomic_uint32_t dtors = 0;
	std::atomic_uint32_t runs = 0;

	mt::Job job;
	job.flags = mt::JobCreationFlags::ManualDelete;
	job.func = [probe = JobCaptureProbe(dtors), &runs]() {
		runs.fetch_add(1, std::memory_order_relaxed);
	};

	const auto handle = tp.add(GAIA_MOV(job));
	tp.submit(handle);
	tp.wait(handle);
	CHECK(runs.load(std::memory_order_relaxed) == 1);
	CHECK(dtors.load(std::memory_order_relaxed) == 0);

	// A reset job runs its callable again.
	tp.reset(handle);
	tp.submit(handle);
	tp.wait(handle);
	CHECK(runs.load(std::memory_order_relaxed) == 2);
	CHECK(dtors.load(std::memory_order_relaxed) == 0);

	tp.del(handle);
	CHECK(dtors.load(std::memory_order_relaxed) == 1);
}

TEST_CASE("Multithreading - Deleting a job that never ran destroys its callable") {
	auto& tp = mt::ThreadPool::get();
	tp.set_max_workers(2, 2);

	for (uint32_t manual = 0; manual < 2; ++manual) {
		CAPTURE(manual);

		std::atomic_uint32_t dtors = 0;
		bool ran = false;

		mt::Job job;
		if (manual != 0)
			job.flags = mt::JobCreationFlags::ManualDelete;
		job.func = [probe = JobCaptureProbe(dtors), &ran]() {
			ran = true;
		};

		const auto handle = tp.add(GAIA_MOV(job));
		CHECK(dtors.load(std::memory_order_relaxed) == 0);
		tp.del(handle);
		CHECK(dtors.load(std::memory_order_relaxed) == 1);
		CHECK_FALSE(ran);
	}
}

TEST_CASE("Multithreading - Job callable destructor may use the thread pool") {
	auto& tp = mt::ThreadPool::get();
	tp.set_max_workers(2, 2);

	std::atomic_uint32_t otherDtors = 0;
	mt::Job other;
	other.func = [probe = JobCaptureProbe(otherDtors)]() {};
	const auto otherHandle = tp.add(GAIA_MOV(other));

	// Deleting the job destroys its callable, whose destructor deletes the other job. That must not deadlock on
	// the lock that serializes job allocation.
	mt::Job job;
	job.flags = mt::JobCreationFlags::ManualDelete;
	job.func = [capture = JobDeletingCapture(otherHandle)]() {};
	const auto handle = tp.add(GAIA_MOV(job));
	tp.submit(handle);
	tp.wait(handle);
	CHECK(otherDtors.load(std::memory_order_relaxed) == 0);

	tp.del(handle);
	CHECK(otherDtors.load(std::memory_order_relaxed) == 1);
}

TEST_CASE("Multithreading - Parallel job callbacks are destroyed before the job is done") {
	auto& tp = mt::ThreadPool::get();
	const auto threads = tp.hw_thread_cnt();
	tp.set_max_workers(threads, threads);

	struct Case {
		uint32_t items;
		uint32_t groupSize;
	};
	// One group job, then many.
	const Case cases[] = {{1, 0}, {4096, 16}};
	for (const auto& c: cases) {
		CAPTURE(c.items);

		std::atomic_uint32_t dtors = 0;
		std::atomic_uint32_t items = 0;

		mt::JobParallel job;
		job.func = [probe = JobCaptureProbe(dtors), &items](const mt::JobArgs& args) {
			items.fetch_add(args.idxEnd - args.idxStart, std::memory_order_relaxed);
		};

		const auto handle = tp.sched_par(GAIA_MOV(job), c.items, c.groupSize);
		tp.wait(handle);

		CHECK(items.load(std::memory_order_relaxed) == c.items);
		CHECK(dtors.load(std::memory_order_relaxed) == 1);
	}
}

TEST_CASE("Multithreading - Jobs leave no SmallBlockAllocator allocations behind") {
	auto& tp = mt::ThreadPool::get();
	const auto threads = tp.hw_thread_cnt();
	tp.set_max_workers(threads, threads);

	auto& alloc = mem::SmallBlockAllocator::get();
	alloc.flush(true);
	const auto before = alloc.stats();

	std::atomic_uint32_t sum = 0;
	{
		// Single jobs, inline and heap-stored.
		mt::Job small;
		small.func = [&sum]() {
			sum.fetch_add(1, std::memory_order_relaxed);
		};
		mt::Job large;
		large.func = [payload = JobLargeCapture{}, &sum]() {
			sum.fetch_add(1U + (uint32_t)payload.bytes[0], std::memory_order_relaxed);
		};
		const auto smallHandle = tp.add(GAIA_MOV(small));
		const auto largeHandle = tp.add(GAIA_MOV(large));
		tp.submit(smallHandle);
		tp.submit(largeHandle);
		tp.wait(smallHandle);
		tp.wait(largeHandle);

		// Owning and non-owning parallel jobs, with one group job and with many.
		JobParallelRefProbe refProbe;
		mt::JobParallelRef jobRef;
		jobRef.pCtx = &refProbe;
		jobRef.invoke = &JobParallelRefProbe::invoke;
		const uint32_t itemCounts[] = {1, 4096};
		for (const auto items: itemCounts) {
			mt::JobParallel job;
			job.func = [payload = JobLargeCapture{}, &sum](const mt::JobArgs& args) {
				sum.fetch_add(args.idxEnd - args.idxStart + (uint32_t)payload.bytes[0], std::memory_order_relaxed);
			};
			tp.wait(tp.sched_par(GAIA_MOV(job), items, items == 1 ? 0 : 16));
			tp.wait(tp.sched_par(jobRef, items, items == 1 ? 0 : 16));
		}
		CHECK(refProbe.items.load(std::memory_order_relaxed) == 1 + 4096);

		// A parallel query job goes through the ECS scheduler.
		TestWorld twld;
		GAIA_FOR(1000) {
			auto e = wld.add();
			wld.add<Position>(e, {1, 0, 0});
		}
		auto q = wld.query().all<Position&>();
		auto queryJob = q.job(
				[](ecs::Iter& it) {
					auto pos = it.view_mut<Position>(0);
					GAIA_FOR_(it.size(), i) pos[i].x += 1.0f;
				},
				ecs::QueryExecType::Parallel);
		queryJob.submit();
		queryJob.wait();
		queryJob.del();
	}
	CHECK(sum.load(std::memory_order_relaxed) == 2 + 1 + 4096);

	alloc.flush(true);
	const auto after = alloc.stats();
	GAIA_FOR(mem::SmallBlockSizeTypeCount) {
		CAPTURE(i);
		CHECK(after.stats[i].num_pages == before.stats[i].num_pages);
		CHECK(after.stats[i].mem_used == before.stats[i].mem_used);
	}
}

TEST_CASE("Multithreading - Nested worker fork-join and dependencies") {
	auto& tp = mt::ThreadPool::get();
	const uint32_t configs[] = {1U, 2U, core::get_max(2U, tp.hw_thread_cnt())};

	for (const uint32_t workerCfg: configs) {
		CAPTURE(workerCfg);
		tp.set_max_workers(workerCfg, workerCfg);

		constexpr uint32_t OuterItems = 32;
		constexpr uint32_t InnerItems = 64;
		std::atomic_uint32_t innerSum{0};
		std::atomic_uint32_t depSum{0};

		mt::JobParallel outerJob;
		outerJob.func = [&tp, &innerSum, &depSum](const mt::JobArgs& outerArgs) {
			for (uint32_t o = outerArgs.idxStart; o < outerArgs.idxEnd; ++o) {
				mt::JobParallel innerJob;
				innerJob.func = [&innerSum](const mt::JobArgs& innerArgs) {
					for (uint32_t k = innerArgs.idxStart; k < innerArgs.idxEnd; ++k)
						innerSum.fetch_add(1, std::memory_order_relaxed);
				};
				const auto innerHandle = tp.sched_par(GAIA_MOV(innerJob), InnerItems, 8);

				// Also build a small dependent subgraph from inside a worker thread.
				std::atomic_uint32_t step{0};
				mt::Job first;
				first.flags = mt::JobCreationFlags::ManualDelete;
				first.func = [&step]() {
					step.store(1, std::memory_order_release);
				};
				mt::Job second;
				second.flags = mt::JobCreationFlags::ManualDelete;
				second.func = [&step, &depSum]() {
					if (step.load(std::memory_order_acquire) == 1)
						depSum.fetch_add(1, std::memory_order_relaxed);
				};
				const auto h1 = tp.add(GAIA_MOV(first));
				const auto h2 = tp.add(GAIA_MOV(second));
				tp.dep(h1, h2);
				tp.submit(h2);
				tp.submit(h1);

				tp.wait(innerHandle);
				tp.wait(h2);
				CHECK(tp.done(h1));
				CHECK(tp.done(h2));
				tp.del(h2);
				tp.del(h1);
			}
		};

		const auto outerHandle = tp.sched_par(GAIA_MOV(outerJob), OuterItems, 1);
		tp.wait(outerHandle);

		CHECK(innerSum.load(std::memory_order_relaxed) == OuterItems * InnerItems);
		CHECK(depSum.load(std::memory_order_relaxed) == OuterItems);
	}
}

TEST_CASE("Multithreading - Cross-priority nested wait does not deadlock") {
	auto& tp = mt::ThreadPool::get();
	// 1 High worker + 1 Low worker (+ main thread).
	tp.set_max_workers(3, 1);

	constexpr uint32_t Rounds = 32;
	std::atomic_uint32_t completed{0};

	for (uint32_t r = 0; r < Rounds; ++r) {
		mt::Job highParent;
		highParent.priority = mt::JobPriority::High;
		highParent.flags = mt::JobCreationFlags::ManualDelete;
		highParent.func = [&tp, &completed]() {
			mt::Job lowChild;
			lowChild.priority = mt::JobPriority::Low;
			lowChild.func = [&completed]() {
				completed.fetch_add(1, std::memory_order_relaxed);
			};
			const auto lowH = tp.sched(GAIA_MOV(lowChild));
			tp.wait(lowH);
		};

		mt::Job lowParent;
		lowParent.priority = mt::JobPriority::Low;
		lowParent.flags = mt::JobCreationFlags::ManualDelete;
		lowParent.func = [&tp, &completed]() {
			mt::Job highChild;
			highChild.priority = mt::JobPriority::High;
			highChild.func = [&completed]() {
				completed.fetch_add(1, std::memory_order_relaxed);
			};
			const auto highH = tp.sched(GAIA_MOV(highChild));
			tp.wait(highH);
		};

		const auto hh = tp.add(GAIA_MOV(highParent));
		const auto lh = tp.add(GAIA_MOV(lowParent));
		tp.submit(hh);
		tp.submit(lh);
		tp.wait(hh);
		tp.wait(lh);
		tp.del(hh);
		tp.del(lh);
	}

	CHECK(completed.load(std::memory_order_relaxed) == Rounds * 2U);
}

TEST_CASE("Multithreading - Multi-waiter and external thread wait with slot recycling") {
	auto& tp = mt::ThreadPool::get();
	const auto threads = core::get_max(2U, tp.hw_thread_cnt());
	tp.set_max_workers(threads, threads);

	constexpr uint32_t Waiters = 4;
	constexpr uint32_t Rounds = 64;
	std::atomic_uint32_t waiterOk{0};

	for (uint32_t r = 0; r < Rounds; ++r) {
		std::atomic_uint32_t payload{0};
		mt::Job job;
		job.flags = mt::JobCreationFlags::ManualDelete;
		job.func = [&payload, &tp]() {
			// Allocate and run auto-deleted churn jobs to stress liveGen slot reuse.
			GAIA_FOR(8) {
				mt::Job churn;
				churn.func = []() {};
				const auto ch = tp.sched(GAIA_MOV(churn));
				tp.wait(ch);
			}
			payload.store(42, std::memory_order_release);
		};
		const auto h = tp.add(GAIA_MOV(job));
		tp.submit(h);

		std::thread extThreads[Waiters];
		GAIA_FOR(Waiters) {
			extThreads[i] = std::thread([&tp, h, &payload, &waiterOk]() {
				CHECK(tp.worker_idx() == mt::BadWorkerIdx);
				CHECK_FALSE(tp.is_main_thread());
				CHECK_FALSE(tp.is_worker_thread());
				tp.wait(h);
				if (tp.done(h) && payload.load(std::memory_order_acquire) == 42)
					waiterOk.fetch_add(1, std::memory_order_relaxed);
			});
		}

		tp.wait(h);
		GAIA_FOR(Waiters) extThreads[i].join();
		CHECK(tp.done(h));
		tp.del(h);
	}

	CHECK(waiterOk.load(std::memory_order_relaxed) == Rounds * Waiters);
}

TEST_CASE("Multithreading - Worker identity, lifecycle hooks, and >27 workers") {
	auto& tp = mt::ThreadPool::get();

	struct HookState {
		mt::ThreadPool* tp = nullptr;
		std::atomic_uint32_t starts{0};
		std::atomic_uint32_t exits{0};
		std::atomic_uint32_t idxMatches{0};
	} state{&tp};

	mt::WorkerHooks hooks{};
	hooks.pCtx = &state;
	hooks.onStart = [](void* pCtx, uint32_t workerIdx) {
		auto& s = *static_cast<HookState*>(pCtx);
		s.starts.fetch_add(1, std::memory_order_relaxed);
		if (s.tp->worker_idx() == workerIdx && s.tp->is_worker_thread() && !s.tp->is_main_thread())
			s.idxMatches.fetch_add(1, std::memory_order_relaxed);
	};
	hooks.onExit = [](void* pCtx, uint32_t workerIdx) {
		auto& s = *static_cast<HookState*>(pCtx);
		s.exits.fetch_add(1, std::memory_order_relaxed);
		if (s.tp->worker_idx() == workerIdx)
			s.idxMatches.fetch_add(1, std::memory_order_relaxed);
	};

	tp.set_max_workers(4, 2);
	tp.set_background_workers(1);
	CHECK(tp.total_workers() == 5U);
	CHECK(tp.worker_idx() == 0U);
	CHECK(tp.is_main_thread());
	CHECK_FALSE(tp.is_worker_thread());

	tp.set_worker_hooks(hooks);
	// Run a small barrier job so all spawned workers have definitely started.
	std::atomic_uint32_t seenMask{0};
	mt::JobParallel probe;
	probe.func = [&tp, &seenMask](const mt::JobArgs&) {
		const auto idx = tp.worker_idx();
		CHECK(idx < tp.total_workers());
		seenMask.fetch_or(1U << idx, std::memory_order_relaxed);
	};
	tp.wait(tp.sched_par(GAIA_MOV(probe), 64, 1));
	CHECK(seenMask.load(std::memory_order_relaxed) != 0);

	// Clear hooks -> triggers onExit for all 4 spawned workers (3 frame + 1 background).
	tp.set_worker_hooks({});
	CHECK(state.starts.load(std::memory_order_relaxed) == 4U);
	CHECK(state.exits.load(std::memory_order_relaxed) == 4U);
	CHECK(state.idxMatches.load(std::memory_order_relaxed) == 8U);

	// Verify >27 workers works cleanly (old cap was 27).
	tp.set_background_workers(0);
	tp.set_max_workers(32, 16);
	CHECK(tp.workers() == 31U);
	CHECK(tp.total_workers() == 32U);

	std::atomic_uint32_t sum{0};
	mt::JobParallel wideJob;
	wideJob.func = [&tp, &sum](const mt::JobArgs& args) {
		CHECK(tp.worker_idx() < 32U);
		sum.fetch_add(args.idxEnd - args.idxStart, std::memory_order_relaxed);
	};
	tp.wait(tp.sched_par(GAIA_MOV(wideJob), 1024, 16));
	CHECK(sum.load(std::memory_order_relaxed) == 1024U);

	// Restore default worker count.
	const auto hw = tp.hw_thread_cnt();
	tp.set_max_workers(hw, hw);
}

TEST_CASE("ECS - Sched optional extensions and batch helpers") {
	auto& tp = mt::ThreadPool::get();
	const auto hw = core::get_max(2U, tp.hw_thread_cnt());
	tp.set_max_workers(hw, hw);

	const auto& def = ecs::sched_def();
	CHECK(ecs::sched_worker_cnt(def) == tp.total_workers());
	CHECK(ecs::sched_worker_idx(def) == 0U);

	// Batch submit & batch wait across multiple tasks.
	constexpr uint32_t TaskCnt = 8;
	std::atomic_uint32_t counter{0};
	ecs::SchedToken tokens[TaskCnt]{};
	GAIA_FOR(TaskCnt) {
		ecs::SchedTaskDesc desc{};
		desc.pCtx = &counter;
		desc.invoke = [](void* pCtx) {
			auto& c = *static_cast<std::atomic_uint32_t*>(pCtx);
			c.fetch_add(1, std::memory_order_relaxed);
		};
		tokens[i] = def.add(def.pCtx, &desc);
	}
	ecs::sched_submit_n(def, tokens, TaskCnt);
	ecs::sched_wait_n(def, tokens, TaskCnt);
	GAIA_FOR(TaskCnt) {
		CHECK(ecs::sched_done(def, tokens[i]));
		ecs::sched_del(def, tokens[i]);
	}
	CHECK(counter.load(std::memory_order_relaxed) == TaskCnt);

	// SchedJob::done() check.
	ecs::SchedTaskDesc singleDesc{};
	singleDesc.pCtx = &counter;
	singleDesc.invoke = [](void* pCtx) {
		auto& c = *static_cast<std::atomic_uint32_t*>(pCtx);
		c.fetch_add(1, std::memory_order_relaxed);
	};
	auto job = ecs::sched_add(def, singleDesc, nullptr, nullptr);
	CHECK_FALSE(job.done());
	job.submit();
	job.wait();
	CHECK(job.done());
	job.del();
	CHECK(counter.load(std::memory_order_relaxed) == TaskCnt + 1U);

	// External scheduler without optional extensions falls back safely.
	ecs::Sched minimal{};
	minimal.sched = [](void*, const ecs::SchedTaskDesc* pDesc) -> ecs::SchedToken {
		pDesc->invoke(pDesc->pCtx);
		return {};
	};
	minimal.wait = [](void*, ecs::SchedToken) {};
	minimal.del = [](void*, ecs::SchedToken) {};
	CHECK(ecs::sched_worker_cnt(minimal) == 0U);
	CHECK(ecs::sched_worker_idx(minimal) == mt::BadWorkerIdx);
	CHECK_FALSE(ecs::sched_done(minimal, {}));
}

TEST_CASE("ECS - External pull scheduler drives ExecPool, ExecScope, and QueryWork") {
	ecs::World world;
	// Register components used by deferred commands before freezing the World.
	(void)world.add<Acceleration>();
	constexpr uint32_t Count = 1500;
	cnt::darray<ecs::Entity> entities;
	entities.reserve(Count);
	GAIA_FOR(Count) {
		auto e = world.add();
		world.add<Position>(e, {float(i), 0.0f, 0.0f});
		world.add<Rotation>(e, {1.0f, 2.0f, 3.0f, 0.0f});
		entities.push_back(e);
	}

	auto q = world.query().all<Position&>().all<const Rotation>();
	auto qChanged = world.query().all<const Position>().changed<Position>();
	qChanged.each([](const Position&) {});

	uint32_t onSetCount = 0;
#if GAIA_OBSERVERS_ENABLED
	const auto coordThread = std::this_thread::get_id();
	world.observer().event(ecs::ObserverEvent::OnSet).all<Position>().on_each([&](const Position&) {
		CHECK(std::this_thread::get_id() == coordThread);
		++onSetCount;
	});
#endif

	constexpr uint32_t ExtThreads = 4;
	ecs::ExecPool pool(world, ExtThreads);
	ecs::QueryWork work;

	// Run two frames reusing the same ExecPool and QueryWork.
	for (uint32_t frame = 0; frame < 2; ++frame) {
		onSetCount = 0;
		ecs::ExecScopeDesc scopeDesc{};
		scopeDesc.pPool = &pool;
		ecs::ExecScope scope(world, scopeDesc);
		CHECK(world.frozen());
		CHECK(world.locked());

		const auto status = work.prepare(q);
		CHECK(status == ecs::QueryJobStatus::Ready);
		CHECK_FALSE(work.empty());
		CHECK(work.entity_cnt() == Count);
		CHECK(work.batch_cnt() > 0U);

		uint32_t rowCheck = 0;
		GAIA_FOR(work.batch_cnt()) {
			const auto range = work.batch_row_range(i);
			CHECK(work.batch_chunk(i) != nullptr);
			CHECK(work.batch_rows(i) == range.idxEnd - range.idxStart);
			rowCheck += work.batch_rows(i);
		}
		CHECK(rowCheck == Count);

		// External pull scheduler using raw std::thread (no ecs::Sched / ThreadPool).
		const uint32_t batchCnt = work.batch_cnt();
		const uint32_t perThread = (batchCnt + ExtThreads - 1U) / ExtThreads;
		std::thread threads[ExtThreads];
		GAIA_FOR(ExtThreads) {
			const uint32_t from = i * perThread;
			const uint32_t to = core::get_min(from + perThread, batchCnt);
			threads[i] = std::thread([&work, &pool, i, from, to, frame]() {
				if (from >= to)
					return;
				work.run_range(ecs::ExecRange{from, to}, pool.worker(i), [frame](ecs::Iter& it) {
					auto pos = it.view_mut<Position>(0);
					auto rot = it.view<Rotation>(1);
					auto ents = it.view<ecs::Entity>();
					auto& cmd = it.cmd_buffer_st();
					GAIA_FOR_(it.size(), r) {
						pos[r].x += rot[r].x;
						pos[r].y += rot[r].y;
						if (frame == 0 && (r == 0)) {
							auto spawned = cmd.add();
							cmd.add<Acceleration>(spawned, {float(ents[r].id()), 0.0f, 0.0f});
						}
					}
				});
			});
		}
		GAIA_FOR(ExtThreads) threads[i].join();

		CHECK(onSetCount == 0U);
		CHECK(scope.commit());
		CHECK_FALSE(world.frozen());
		CHECK_FALSE(world.locked());
#if GAIA_OBSERVERS_ENABLED
		CHECK(onSetCount == Count);
#endif
	}

	// Verify both frames accumulated accurately.
	GAIA_FOR(Count) {
		const auto& p = world.get<Position>(entities[i]);
		CHECK(p.x == doctest::Approx(float(i) + 2.0f));
		CHECK(p.y == doctest::Approx(4.0f));
	}

	// Verify deferred chunk versions were published for changed<Position>().
	uint32_t changedHits = 0;
	qChanged.each([&](const Position&) {
		++changedHits;
	});
	CHECK(changedHits == Count);

	// Verify deterministic command slices spawned one Acceleration entity per batch in frame 0.
	uint32_t accCount = 0;
	world.query().all<const Acceleration>().each([&](const Acceleration&) {
		++accCount;
	});
	CHECK(accCount == work.batch_cnt());

	// Also verify typed QueryWork::prepare_typed + run_range.
	{
		ecs::ExecScopeDesc scopeDesc{};
		scopeDesc.pPool = &pool;
		ecs::ExecScope scope(world, scopeDesc);
		auto fn = [](Position& p, const Rotation& v) {
			p.z += v.z;
		};
		CHECK(work.prepare_typed<decltype(fn)>(q) == ecs::QueryJobStatus::Ready);
		work.run_range(ecs::ExecRange{0, work.batch_cnt()}, pool.worker(0), fn);
		CHECK(scope.commit());
	}
	CHECK(world.get<Position>(entities[0]).z == doctest::Approx(3.0f));
}
