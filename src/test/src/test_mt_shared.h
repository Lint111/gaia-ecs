#pragma once

// Helpers used by more than one test_mt_*.cpp.

#include "test_common.h"
#include <chrono>
#include <condition_variable>
#include <limits>
#include <mutex>
#include <thread>

namespace {
	using ArenaTestHooks = mem::detail::ArenaTestHooks;
} // namespace

struct JobParallelRefProbe {
	std::atomic_uint32_t items = 0;
	std::atomic_uint32_t batches = 0;

	static void invoke(void* pCtx, const mt::JobArgs& args) {
		auto& ctx = *(JobParallelRefProbe*)pCtx;
		ctx.items.fetch_add(args.idxEnd - args.idxStart, std::memory_order_relaxed);
		ctx.batches.fetch_add(1, std::memory_order_relaxed);
	}
};

struct ExternalExecProbeComp {
	uint32_t value = 0;
};

struct ExternalSchedProbe {
	ecs::SchedParDesc addedParallel[8]{};
	uint32_t waitsBeforeParallelAdd[8]{};
	ecs::SchedTaskDesc addedTasks[8]{};
	uint32_t runParallelCalls = 0;
	uint32_t addTaskCalls = 0;
	uint32_t addParallelCalls = 0;
	uint32_t submitCalls = 0;
	uint32_t depCalls = 0;
	uint32_t waitCalls = 0;
	uint32_t delCalls = 0;
	uint32_t invokeCalls = 0;
	uint32_t itemsProcessed = 0;
	ecs::QueryExecType lastExecType = ecs::QueryExecType::Default;
	uint32_t lastItemCount = 0;
	uint32_t lastGroupSize = 0;
	ecs::SchedToken depFirst[8]{};
	ecs::SchedToken depSecond[8]{};

	static ecs::SchedToken run_parallel(void* pCtx, const ecs::SchedParDesc* pDesc) {
		auto& probe = *(ExternalSchedProbe*)pCtx;
		++probe.runParallelCalls;
		probe.lastExecType = pDesc->execType;
		probe.lastItemCount = pDesc->itemCount;
		probe.lastGroupSize = pDesc->groupSize;

		const auto mid = pDesc->itemCount > 1 ? pDesc->itemCount / 2 : pDesc->itemCount;
		if (mid != 0) {
			pDesc->invoke(pDesc->pCtx, 0, mid);
			++probe.invokeCalls;
			probe.itemsProcessed += mid;
		}
		if (mid < pDesc->itemCount) {
			pDesc->invoke(pDesc->pCtx, mid, pDesc->itemCount);
			++probe.invokeCalls;
			probe.itemsProcessed += pDesc->itemCount - mid;
		}

		ecs::SchedToken token{};
		token.value[0] = probe.runParallelCalls;
		token.value[1] = pDesc->itemCount;
		return token;
	}

	static ecs::SchedToken add_task(void* pCtx, const ecs::SchedTaskDesc* pDesc) {
		auto& probe = *(ExternalSchedProbe*)pCtx;
		++probe.addTaskCalls;
		probe.addedTasks[probe.addTaskCalls - 1] = *pDesc;

		ecs::SchedToken token{};
		token.value[0] = probe.addTaskCalls;
		token.value[1] = 0;
		return token;
	}

	static ecs::SchedToken add_parallel(void* pCtx, const ecs::SchedParDesc* pDesc) {
		auto& probe = *(ExternalSchedProbe*)pCtx;
		++probe.addParallelCalls;
		probe.lastExecType = pDesc->execType;
		probe.lastItemCount = pDesc->itemCount;
		probe.lastGroupSize = pDesc->groupSize;
		probe.addedParallel[probe.addParallelCalls - 1] = *pDesc;
		probe.waitsBeforeParallelAdd[probe.addParallelCalls - 1] = probe.waitCalls;

		ecs::SchedToken token{};
		token.value[0] = probe.addParallelCalls;
		token.value[1] = pDesc->itemCount;
		return token;
	}

	static void submit(void* pCtx, ecs::SchedToken token) {
		auto& probe = *(ExternalSchedProbe*)pCtx;
		++probe.submitCalls;
		if (token.value[1] == 0) {
			auto& desc = probe.addedTasks[(uint32_t)token.value[0] - 1];
			desc.invoke(desc.pCtx);
			++probe.invokeCalls;
			return;
		}

		auto& desc = probe.addedParallel[(uint32_t)token.value[0] - 1];
		const auto mid = desc.itemCount > 1 ? desc.itemCount / 2 : desc.itemCount;
		if (mid != 0) {
			desc.invoke(desc.pCtx, 0, mid);
			++probe.invokeCalls;
			probe.itemsProcessed += mid;
		}
		if (mid < desc.itemCount) {
			desc.invoke(desc.pCtx, mid, desc.itemCount);
			++probe.invokeCalls;
			probe.itemsProcessed += desc.itemCount - mid;
		}
	}

	static void dep(void* pCtx, ecs::SchedToken tokenFirst, ecs::SchedToken tokenSecond) {
		auto& probe = *(ExternalSchedProbe*)pCtx;
		probe.depFirst[probe.depCalls] = tokenFirst;
		probe.depSecond[probe.depCalls] = tokenSecond;
		++probe.depCalls;
	}

	static void wait(void* pCtx, ecs::SchedToken) {
		auto& probe = *(ExternalSchedProbe*)pCtx;
		++probe.waitCalls;
	}

	static void del(void* pCtx, ecs::SchedToken) {
		auto& probe = *(ExternalSchedProbe*)pCtx;
		++probe.delCalls;
	}

	GAIA_NODISCARD ecs::Sched sched() {
		ecs::Sched sched{};
		sched.pCtx = this;
		sched.sched_par = &ExternalSchedProbe::run_parallel;
		sched.add = &ExternalSchedProbe::add_task;
		sched.add_par = &ExternalSchedProbe::add_parallel;
		sched.submit = &ExternalSchedProbe::submit;
		sched.dep = &ExternalSchedProbe::dep;
		sched.wait = &ExternalSchedProbe::wait;
		sched.del = &ExternalSchedProbe::del;
		return sched;
	}
};

static inline uint32_t JobSystemFunc(std::span<const uint32_t> arr) {
	uint32_t sum = 0;
	GAIA_EACH(arr) sum += arr[i];
	return sum;
}
