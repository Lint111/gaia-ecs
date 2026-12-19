#include <chrono>
#include <cstdio>
#include <thread>

#include <gaia.h>

#include "test_futex_tu.h"

//! Two translation units include futex.h and are linked together. The per-thread wait node must be
//! usable from both without a multiple definition of any symbol, and wait/wake must work
//! from threads entering through either one.
//! \note The multiple-definition failure of the former `inline thread_local t_WaitNode` is MinGW-only.
//!       It is not reproducible on Linux g++, where this test is a functional check only.
int main() {
	std::atomic_uint32_t futex1{0};
	std::atomic_uint32_t futex2{0};
	std::atomic_uint32_t returned{0};

	std::thread t1([&] {
		(void)gaia::mt::Futex::wait(&futex1, 0, 1);
		++returned;
	});
	std::thread t2([&] {
		futex_tu2_wait(&futex2);
		++returned;
	});

	// Keep waking until both waiters returned (a waiter may not be queued yet; a late one sees the changed value).
	const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
	while (returned.load() < 2 && std::chrono::steady_clock::now() < deadline) {
		futex1.store(1);
		futex2.store(1);
		gaia::mt::Futex::wake(&futex1, 1);
		gaia::mt::Futex::wake(&futex2, 1);
		std::this_thread::sleep_for(std::chrono::milliseconds(1));
	}

	if (returned.load() != 2) {
		std::fprintf(stderr, "futex wait/wake across TUs failed: returned=%u\n", returned.load());
		std::_Exit(1); // joining would hang on a stuck waiter
	}
	t1.join();
	t2.join();
	return 0;
}
