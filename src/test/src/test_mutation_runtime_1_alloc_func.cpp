#include "test_common.h"
#include <thread>

namespace {
	struct PagedAllocatorProbe {
		uint32_t value = 0;
	};

	struct SmallFuncLargeCallable {
		uint32_t* pValue = nullptr;
		uint8_t payload[128]{};

		void operator()() {
			GAIA_ASSERT(pValue != nullptr);
			++(*pValue);
		}
	};

	struct SmallFuncTrackedSmallCallable {
		uint32_t* pCalls = nullptr;
		uint32_t* pDtors = nullptr;

		SmallFuncTrackedSmallCallable(uint32_t& calls, uint32_t& dtors): pCalls(&calls), pDtors(&dtors) {}
		SmallFuncTrackedSmallCallable(SmallFuncTrackedSmallCallable&& other) noexcept:
				pCalls(other.pCalls), pDtors(other.pDtors) {
			other.pCalls = nullptr;
			other.pDtors = nullptr;
		}
		SmallFuncTrackedSmallCallable(const SmallFuncTrackedSmallCallable&) = delete;
		SmallFuncTrackedSmallCallable& operator=(SmallFuncTrackedSmallCallable&&) = delete;
		SmallFuncTrackedSmallCallable& operator=(const SmallFuncTrackedSmallCallable&) = delete;

		~SmallFuncTrackedSmallCallable() {
			if (pDtors != nullptr)
				++(*pDtors);
		}

		void operator()() {
			GAIA_ASSERT(pCalls != nullptr);
			++(*pCalls);
		}
	};

	struct SmallFuncTrackedLargeCallable {
		uint32_t* pCalls = nullptr;
		uint32_t* pDtors = nullptr;
		uint8_t payload[128]{};

		SmallFuncTrackedLargeCallable(uint32_t& calls, uint32_t& dtors): pCalls(&calls), pDtors(&dtors) {}
		SmallFuncTrackedLargeCallable(SmallFuncTrackedLargeCallable&& other) noexcept:
				pCalls(other.pCalls), pDtors(other.pDtors) {
			other.pCalls = nullptr;
			other.pDtors = nullptr;
		}
		SmallFuncTrackedLargeCallable(const SmallFuncTrackedLargeCallable&) = delete;
		SmallFuncTrackedLargeCallable& operator=(SmallFuncTrackedLargeCallable&&) = delete;
		SmallFuncTrackedLargeCallable& operator=(const SmallFuncTrackedLargeCallable&) = delete;

		~SmallFuncTrackedLargeCallable() {
			if (pDtors != nullptr)
				++(*pDtors);
		}

		void operator()() {
			GAIA_ASSERT(pCalls != nullptr);
			++(*pCalls);
		}
	};

	struct SmallFuncTrackedHeapCallable {
		uint32_t* pCalls = nullptr;
		uint32_t* pDtors = nullptr;
		uint8_t payload[640]{};

		SmallFuncTrackedHeapCallable(uint32_t& calls, uint32_t& dtors): pCalls(&calls), pDtors(&dtors) {}
		SmallFuncTrackedHeapCallable(SmallFuncTrackedHeapCallable&& other) noexcept:
				pCalls(other.pCalls), pDtors(other.pDtors) {
			other.pCalls = nullptr;
			other.pDtors = nullptr;
		}
		SmallFuncTrackedHeapCallable(const SmallFuncTrackedHeapCallable&) = delete;
		SmallFuncTrackedHeapCallable& operator=(SmallFuncTrackedHeapCallable&&) = delete;
		SmallFuncTrackedHeapCallable& operator=(const SmallFuncTrackedHeapCallable&) = delete;

		~SmallFuncTrackedHeapCallable() {
			if (pDtors != nullptr)
				++(*pDtors);
		}

		void operator()() {
			GAIA_ASSERT(pCalls != nullptr);
			++(*pCalls);
		}
	};

	struct MoveFuncTrackedSmallCallable {
		int32_t* pCalls = nullptr;
		int32_t* pDtors = nullptr;
		int32_t bias = 0;

		MoveFuncTrackedSmallCallable(int32_t& calls, int32_t& dtors, int32_t value):
				pCalls(&calls), pDtors(&dtors), bias(value) {}
		MoveFuncTrackedSmallCallable(MoveFuncTrackedSmallCallable&& other) noexcept:
				pCalls(other.pCalls), pDtors(other.pDtors), bias(other.bias) {
			other.pCalls = nullptr;
			other.pDtors = nullptr;
		}
		MoveFuncTrackedSmallCallable(const MoveFuncTrackedSmallCallable&) = delete;
		MoveFuncTrackedSmallCallable& operator=(MoveFuncTrackedSmallCallable&&) = delete;
		MoveFuncTrackedSmallCallable& operator=(const MoveFuncTrackedSmallCallable&) = delete;

		~MoveFuncTrackedSmallCallable() {
			if (pDtors != nullptr)
				++(*pDtors);
		}

		int32_t operator()(int32_t lhs, int32_t rhs) {
			GAIA_ASSERT(pCalls != nullptr);
			++(*pCalls);
			return lhs + rhs + bias;
		}
	};

	struct MoveFuncTrackedLargeCallable {
		int32_t* pCalls = nullptr;
		int32_t* pDtors = nullptr;
		int32_t bias = 0;
		uint8_t payload[128]{};

		MoveFuncTrackedLargeCallable(int32_t& calls, int32_t& dtors, int32_t value):
				pCalls(&calls), pDtors(&dtors), bias(value) {}
		MoveFuncTrackedLargeCallable(MoveFuncTrackedLargeCallable&& other) noexcept:
				pCalls(other.pCalls), pDtors(other.pDtors), bias(other.bias) {
			other.pCalls = nullptr;
			other.pDtors = nullptr;
		}
		MoveFuncTrackedLargeCallable(const MoveFuncTrackedLargeCallable&) = delete;
		MoveFuncTrackedLargeCallable& operator=(MoveFuncTrackedLargeCallable&&) = delete;
		MoveFuncTrackedLargeCallable& operator=(const MoveFuncTrackedLargeCallable&) = delete;

		~MoveFuncTrackedLargeCallable() {
			if (pDtors != nullptr)
				++(*pDtors);
		}

		int32_t operator()(int32_t lhs, int32_t rhs) {
			GAIA_ASSERT(pCalls != nullptr);
			++(*pCalls);
			return lhs + rhs + bias;
		}
	};

	struct MoveFuncTrackedHeapCallable {
		int32_t* pCalls = nullptr;
		int32_t* pDtors = nullptr;
		int32_t bias = 0;
		uint8_t payload[640]{};

		MoveFuncTrackedHeapCallable(int32_t& calls, int32_t& dtors, int32_t value):
				pCalls(&calls), pDtors(&dtors), bias(value) {}
		MoveFuncTrackedHeapCallable(MoveFuncTrackedHeapCallable&& other) noexcept:
				pCalls(other.pCalls), pDtors(other.pDtors), bias(other.bias) {
			other.pCalls = nullptr;
			other.pDtors = nullptr;
		}
		MoveFuncTrackedHeapCallable(const MoveFuncTrackedHeapCallable&) = delete;
		MoveFuncTrackedHeapCallable& operator=(MoveFuncTrackedHeapCallable&&) = delete;
		MoveFuncTrackedHeapCallable& operator=(const MoveFuncTrackedHeapCallable&) = delete;

		~MoveFuncTrackedHeapCallable() {
			if (pDtors != nullptr)
				++(*pDtors);
		}

		int32_t operator()(int32_t lhs, int32_t rhs) {
			GAIA_ASSERT(pCalls != nullptr);
			++(*pCalls);
			return lhs + rhs + bias;
		}
	};

	struct SmallBlockMacroSmallObject {
		uint32_t value = 0;
		uint32_t* pDtors = nullptr;
		uint8_t payload[64]{};

		GAIA_USE_SMALLBLOCK(SmallBlockMacroSmallObject)

		SmallBlockMacroSmallObject() = default;
		SmallBlockMacroSmallObject(uint32_t v, uint32_t& dtors): value(v), pDtors(&dtors) {}

		~SmallBlockMacroSmallObject() {
			if (pDtors != nullptr)
				++(*pDtors);
		}
	};
} // namespace

TEST_CASE("add_n") {
	TestWorld twld;

	auto qa = wld.query().all<Acceleration>();
	auto qp = wld.query().all<Position>();

	auto e = wld.add();
	wld.add<Acceleration>(e, {1.f, 1.f, 1.f});
	wld.add<Position>(e, {2.f, 2.f, 2.f});

	constexpr uint32_t N = 1000;

	wld.add_n(e, N);

	{
		uint32_t cnt = 0;
		qa.each([&](ecs::Entity ent, const Acceleration& a) {
			++cnt;

			if (ent == e) {
				CHECK(a.x == 1.f);
				CHECK(a.y == 1.f);
				CHECK(a.z == 1.f);
			} else {
				// CHECK(a.x == 0.f);
				// CHECK(a.y == 0.f);
				// CHECK(a.z == 0.f);
			}
		});
		CHECK(cnt == N + 1);
	}
	{
		uint32_t cnt = 0;
		qp.each([&](ecs::Entity ent, const Position& p) {
			++cnt;

			if (ent == e) {
				CHECK(p.x == 2.f);
				CHECK(p.y == 2.f);
				CHECK(p.z == 2.f);
			} else {
				// CHECK(p.x == 0.f);
				// CHECK(p.y == 0.f);
				// CHECK(p.z == 0.f);
			}
		});
		CHECK(cnt == N + 1);
	}
}

TEST_CASE("copy_n") {
	TestWorld twld;

	auto qa = wld.query().all<Acceleration>();
	auto qp = wld.query().all<Position>();

	auto e = wld.add();
	wld.add<Acceleration>(e, {1.f, 1.f, 1.f});
	wld.add<Position>(e, {2.f, 2.f, 2.f});

	{
		const auto& a = wld.get<Acceleration>(e);
		CHECK(a.x == 1.f);
		CHECK(a.y == 1.f);
		CHECK(a.z == 1.f);
	}
	{
		const auto& p = wld.get<Position>(e);
		CHECK(p.x == 2.f);
		CHECK(p.y == 2.f);
		CHECK(p.z == 2.f);
	}

	constexpr uint32_t N = 1000;

	wld.copy_n(e, N);

	{
		uint32_t cnt = 0;
		qa.each([&](const Acceleration& a) {
			++cnt;

			CHECK(a.x == 1.f);
			CHECK(a.y == 1.f);
			CHECK(a.z == 1.f);
		});
		CHECK(cnt == N + 1);
	}
	{
		uint32_t cnt = 0;
		qp.each([&](const Position& p) {
			++cnt;

			CHECK(p.x == 2.f);
			CHECK(p.y == 2.f);
			CHECK(p.z == 2.f);
		});
		CHECK(cnt == N + 1);
	}
}

TEST_CASE("Set") {
	TestWorld twld;

	constexpr uint32_t N = 100;
	constexpr uint32_t NE = 10;
	cnt::darr<ecs::Entity> arr;
	arr.reserve(N);
	cnt::darr<ecs::Entity> arre;
	arr.reserve(NE);

	GAIA_FOR(NE) {
		auto e = wld.add();
		arre.push_back(e);
	}

	GAIA_FOR(N) {
		const auto ent = wld.add();
		arr.push_back(ent);
		wld.add<Position>(ent, {});
		wld.add<Rotation>(ent, {});
		wld.add<Scale>(ent, {});
		wld.add<Acceleration>(ent, {});
		wld.add<Else>(ent, {});
		GAIA_FOR_(NE, j) {
			auto e = arre[j];
			wld.add(ent, e);
		}
	}

	// Default values
	for (const auto ent: arr) {
		auto r = wld.get<Rotation>(ent);
		CHECK(r.x == 0.f);
		CHECK(r.y == 0.f);
		CHECK(r.z == 0.f);
		CHECK(r.w == 0.f);

		auto s = wld.get<Scale>(ent);
		CHECK(s.x == 0.f);
		CHECK(s.y == 0.f);
		CHECK(s.z == 0.f);

		auto e = wld.get<Else>(ent);
		CHECK(e.value == false);
	}

	// Modify values
	{
		ecs::Query q = wld.query().all<Rotation&>().all<Scale&>().all<Else&>();

		q.each([&](ecs::Iter& it) {
			auto rotationView = it.view_mut<Rotation>();
			auto scaleView = it.view_mut<Scale>();
			auto elseView = it.view_mut<Else>();

			GAIA_EACH(it) {
				rotationView[i] = {1, 2, 3, 4};
				scaleView[i] = {11, 22, 33};
				elseView[i] = {true};
			}
		});

		q.each([&](ecs::Iter& it) {
			auto rotationView = it.view<Rotation>();
			auto scaleView = it.view<Scale>();
			auto elseView = it.view<Else>();

			GAIA_EACH(it) {
				auto r = rotationView[i];
				CHECK(r.x == 1.f);
				CHECK(r.y == 2.f);
				CHECK(r.z == 3.f);
				CHECK(r.w == 4.f);

				auto s = scaleView[i];
				CHECK(s.x == 11.f);
				CHECK(s.y == 22.f);
				CHECK(s.z == 33.f);

				auto e = elseView[i];
				CHECK(e.value == true);
			}
		});

		{
			uint32_t entIdx = 0;
			q.each([&](ecs::Entity ent) {
				CHECK(ent == arr[entIdx++]);
			});
			entIdx = 0;
			q.each([&](ecs::Iter& it) {
				auto entityView = it.view<ecs::Entity>();
				GAIA_EACH(it) {
					CHECK(entityView[i] == arr[entIdx++]);
				}
			});
		}

		for (const auto ent: arr) {
			auto r = wld.get<Rotation>(ent);
			CHECK(r.x == 1.f);
			CHECK(r.y == 2.f);
			CHECK(r.z == 3.f);
			CHECK(r.w == 4.f);

			auto s = wld.get<Scale>(ent);
			CHECK(s.x == 11.f);
			CHECK(s.y == 22.f);
			CHECK(s.z == 33.f);

			auto e = wld.get<Else>(ent);
			CHECK(e.value == true);
		}
	}

	// Modify values + view idx
	{
		ecs::Query q = wld.query().all<Rotation&>().all<Scale&>().all<Else&>();

		q.each([&](ecs::Iter& it) {
			auto rotationView = it.view_mut<Rotation>(0);
			auto scaleView = it.view_mut<Scale>(1);
			auto elseView = it.view_mut<Else>(2);

			GAIA_EACH(it) {
				rotationView[i] = {1, 2, 3, 4};
				scaleView[i] = {11, 22, 33};
				elseView[i] = {true};
			}
		});

		q.each([&](ecs::Iter& it) {
			auto rotationView = it.view<Rotation>(0);
			auto scaleView = it.view<Scale>(1);
			auto elseView = it.view<Else>(2);

			GAIA_EACH(it) {
				auto r = rotationView[i];
				CHECK(r.x == 1.f);
				CHECK(r.y == 2.f);
				CHECK(r.z == 3.f);
				CHECK(r.w == 4.f);

				auto s = scaleView[i];
				CHECK(s.x == 11.f);
				CHECK(s.y == 22.f);
				CHECK(s.z == 33.f);

				auto e = elseView[i];
				CHECK(e.value == true);
			}
		});

		for (const auto ent: arr) {
			auto r = wld.get<Rotation>(ent);
			CHECK(r.x == 1.f);
			CHECK(r.y == 2.f);
			CHECK(r.z == 3.f);
			CHECK(r.w == 4.f);

			auto s = wld.get<Scale>(ent);
			CHECK(s.x == 11.f);
			CHECK(s.y == 22.f);
			CHECK(s.z == 33.f);

			auto e = wld.get<Else>(ent);
			CHECK(e.value == true);
		}
	}

	// Add one more component and check if the values are still fine after creating a new archetype
	{
		auto ent = wld.copy(arr[0]);
		wld.add<Position>(ent, {5, 6, 7});

		auto r = wld.get<Rotation>(ent);
		CHECK(r.x == 1.f);
		CHECK(r.y == 2.f);
		CHECK(r.z == 3.f);
		CHECK(r.w == 4.f);

		auto s = wld.get<Scale>(ent);
		CHECK(s.x == 11.f);
		CHECK(s.y == 22.f);
		CHECK(s.z == 33.f);

		auto e = wld.get<Else>(ent);
		CHECK(e.value == true);
	}
}

TEST_CASE("Set") {
	TestWorld twld;

	constexpr uint32_t N = 100;
	cnt::darr<ecs::Entity> arr;
	arr.reserve(N);

	GAIA_FOR(N) {
		arr.push_back(wld.add());
		wld.add<Rotation>(arr.back(), {});
		wld.add<Scale>(arr.back(), {});
		wld.add<Else>(arr.back(), {});
	}

	// Default values
	for (const auto ent: arr) {
		auto r = wld.get<Rotation>(ent);
		CHECK(r.x == 0.f);
		CHECK(r.y == 0.f);
		CHECK(r.z == 0.f);
		CHECK(r.w == 0.f);

		auto s = wld.get<Scale>(ent);
		CHECK(s.x == 0.f);
		CHECK(s.y == 0.f);
		CHECK(s.z == 0.f);

		auto e = wld.get<Else>(ent);
		CHECK(e.value == false);
	}

	// Modify values
	{
		ecs::Query q = wld.query().all<Rotation&>().all<Scale&>().all<Else&>();

		q.each([&](ecs::Iter& it) {
			auto rotationView = it.view_mut<Rotation>();
			auto scaleView = it.view_mut<Scale>();
			auto elseView = it.view_mut<Else>();

			GAIA_EACH(it) {
				rotationView[i] = {1, 2, 3, 4};
				scaleView[i] = {11, 22, 33};
				elseView[i] = {true};
			}
		});

		{
			for (const auto ent: arr) {
				auto r = wld.get<Rotation>(ent);
				CHECK(r.x == 1.f);
				CHECK(r.y == 2.f);
				CHECK(r.z == 3.f);
				CHECK(r.w == 4.f);

				auto s = wld.get<Scale>(ent);
				CHECK(s.x == 11.f);
				CHECK(s.y == 22.f);
				CHECK(s.z == 33.f);

				auto e = wld.get<Else>(ent);
				CHECK(e.value == true);
			}
		}
	}
}

TEST_CASE("Components - non trivial") {
	TestWorld twld;

	constexpr uint32_t N = 100;
	cnt::darr<ecs::Entity> arr;
	arr.reserve(N);

	GAIA_FOR(N) {
		arr.push_back(wld.add());
		wld.add<StringComponent>(arr.back(), {});
		wld.add<StringComponent2>(arr.back(), {});
		wld.add<PositionNonTrivial>(arr.back(), {});
	}

	// Default values
	for (const auto ent: arr) {
		const auto& s1 = wld.get<StringComponent>(ent);
		CHECK(s1.value.empty());

		{
			auto s2 = wld.get<StringComponent2>(ent);
			CHECK(s2.value == StringComponent2DefaultValue);
		}
		{
			const auto& s2 = wld.get<StringComponent2>(ent);
			CHECK(s2.value == StringComponent2DefaultValue);
		}

		const auto& p = wld.get<PositionNonTrivial>(ent);
		CHECK(p.x == 1.f);
		CHECK(p.y == 2.f);
		CHECK(p.z == 3.f);
	}

	// Modify values
	{
		ecs::Query q = wld.query().all<StringComponent&>().all<StringComponent2&>().all<PositionNonTrivial&>();

		q.each([&](ecs::Iter& it) {
			auto strView = it.view_mut<StringComponent>();
			auto str2View = it.view_mut<StringComponent2>();
			auto posView = it.view_mut<PositionNonTrivial>();

			GAIA_EACH(it) {
				strView[i] = {StringComponentDefaultValue};
				str2View[i].value.assign(StringComponent2DefaultValue_2);
				posView[i] = {111, 222, 333};
			}
		});

		q.each([&](ecs::Iter& it) {
			auto strView = it.view_mut<StringComponent>(0);
			auto str2View = it.view_mut<StringComponent2>(1);
			auto posView = it.view_mut<PositionNonTrivial>(2);

			GAIA_EACH(it) {
				strView[i] = {StringComponentDefaultValue};
				str2View[i].value.assign(StringComponent2DefaultValue_2);
				posView[i] = {111, 222, 333};
			}
		});

		for (const auto ent: arr) {
			const auto& s1 = wld.get<StringComponent>(ent);
			CHECK(s1.value == StringComponentDefaultValue);

			const auto& s2 = wld.get<StringComponent2>(ent);
			CHECK(s2.value == StringComponent2DefaultValue_2);

			const auto& p = wld.get<PositionNonTrivial>(ent);
			CHECK(p.x == 111.f);
			CHECK(p.y == 222.f);
			CHECK(p.z == 333.f);
		}
	}

	// Add one more component and check if the values are still fine after creating a new archetype
	{
		auto ent = wld.copy(arr[0]);
		wld.add<Position>(ent, {5, 6, 7});

		const auto& s1 = wld.get<StringComponent>(ent);
		CHECK(s1.value == StringComponentDefaultValue);

		const auto& s2 = wld.get<StringComponent2>(ent);
		CHECK(s2.value == StringComponent2DefaultValue_2);

		const auto& p = wld.get<PositionNonTrivial>(ent);
		CHECK(p.x == 111.f);
		CHECK(p.y == 222.f);
		CHECK(p.z == 333.f);
	}
}

#if GAIA_ECS_CHUNK_ALLOCATOR
TEST_CASE("ChunkAllocator") {
	SUBCASE("size class thresholds") {
		CHECK(ecs::mem_block_size_type(1) == 0);
		CHECK(ecs::mem_block_size_type(ecs::MinMemoryBlockSize) == 0);
		CHECK(ecs::mem_block_size_type(ecs::MinMemoryBlockSize + 1) == 1);
		CHECK(ecs::mem_block_size_type(ecs::MinMemoryBlockSize * 2) == 1);
		CHECK(ecs::mem_block_size_type(ecs::MinMemoryBlockSize * 2 + 1) == 2);
		CHECK(ecs::mem_block_size_type(ecs::MinMemoryBlockSize * 4) == 2);
		CHECK(ecs::mem_block_size_type(ecs::MinMemoryBlockSize * 4 + 1) == 3);
		CHECK(ecs::mem_block_size_type(ecs::MaxMemoryBlockSize) == 3);
	}

	SUBCASE("stats report used memory per size class") {
		auto& alloc = ecs::ChunkAllocator::get();
		alloc.flush(true);
		alloc.verify();

		constexpr auto NBlocks = ecs::detail::MemoryPage::NBlocks;

		void* p8k = alloc.alloc(ecs::MinMemoryBlockSize);
		void* p16k = alloc.alloc(ecs::MinMemoryBlockSize * 2);
		void* p32k = alloc.alloc(ecs::MinMemoryBlockSize * 4);
		void* p64k = alloc.alloc(ecs::MaxMemoryBlockSize);

		{
			const auto stats = alloc.stats();
			CHECK(stats.stats[0].num_pages == 1);
			CHECK(stats.stats[1].num_pages == 1);
			CHECK(stats.stats[2].num_pages == 1);
			CHECK(stats.stats[3].num_pages == 1);
			CHECK(stats.stats[0].num_pages_free == 1);
			CHECK(stats.stats[1].num_pages_free == 1);
			CHECK(stats.stats[2].num_pages_free == 1);
	#if GAIA_DEBUG
			CHECK(stats.stats[0].num_pages_empty == 0);
			CHECK(stats.stats[1].num_pages_empty == 0);
			CHECK(stats.stats[2].num_pages_empty == 0);
	#endif

			CHECK(stats.stats[0].mem_total == (uint64_t)ecs::mem_block_size(0) * NBlocks);
			CHECK(stats.stats[1].mem_total == (uint64_t)ecs::mem_block_size(1) * NBlocks);
			CHECK(stats.stats[2].mem_total == (uint64_t)ecs::mem_block_size(2) * NBlocks);
			CHECK(stats.stats[3].mem_total == (uint64_t)ecs::mem_block_size(3) * NBlocks);

			CHECK(stats.stats[0].mem_used == ecs::mem_block_size(0));
			CHECK(stats.stats[1].mem_used == ecs::mem_block_size(1));
			CHECK(stats.stats[2].mem_used == ecs::mem_block_size(2));
	#if GAIA_DEBUG
			CHECK(stats.stats[0].mem_requested == ecs::mem_block_size(0));
			CHECK(stats.stats[1].mem_requested == ecs::mem_block_size(1));
			CHECK(stats.stats[2].mem_requested == ecs::mem_block_size(2));
	#endif
		}

		alloc.free(p8k);
		alloc.free(p16k);
		alloc.free(p32k);
		alloc.free(p64k);
		alloc.verify();
		alloc.flush();

		{
			const auto stats = alloc.stats();
			CHECK(stats.stats[0].num_pages == 1);
			CHECK(stats.stats[1].num_pages == 1);
			CHECK(stats.stats[2].num_pages == 0);
			CHECK(stats.stats[3].num_pages == 0);
			CHECK(stats.stats[0].num_pages_free == 1);
			CHECK(stats.stats[1].num_pages_free == 1);
			CHECK(stats.stats[2].num_pages_free == 0);
	#if GAIA_DEBUG
			CHECK(stats.stats[0].num_pages_empty == 1);
			CHECK(stats.stats[1].num_pages_empty == 1);
			CHECK(stats.stats[2].num_pages_empty == 0);
	#endif
			CHECK(stats.stats[0].mem_total == (uint64_t)ecs::mem_block_size(0) * NBlocks);
			CHECK(stats.stats[1].mem_total == (uint64_t)ecs::mem_block_size(1) * NBlocks);
			CHECK(stats.stats[2].mem_total == 0);
			CHECK(stats.stats[3].mem_total == 0);
			CHECK(stats.stats[0].mem_used == 0);
			CHECK(stats.stats[1].mem_used == 0);
			CHECK(stats.stats[2].mem_used == 0);
	#if GAIA_DEBUG
			CHECK(stats.stats[0].mem_requested == 0);
			CHECK(stats.stats[1].mem_requested == 0);
			CHECK(stats.stats[2].mem_requested == 0);
	#endif
		}

		alloc.flush(true);
		alloc.verify();
		{
			const auto stats = alloc.stats();
			CHECK(stats.stats[0].num_pages == 0);
			CHECK(stats.stats[1].num_pages == 0);
			CHECK(stats.stats[2].num_pages == 0);
			CHECK(stats.stats[3].num_pages == 0);
			CHECK(stats.stats[0].num_pages_free == 0);
			CHECK(stats.stats[1].num_pages_free == 0);
			CHECK(stats.stats[2].num_pages_free == 0);
			CHECK(stats.stats[3].num_pages_free == 0);
			CHECK(stats.stats[0].mem_total == 0);
			CHECK(stats.stats[1].mem_total == 0);
			CHECK(stats.stats[2].mem_total == 0);
			CHECK(stats.stats[3].mem_total == 0);
			CHECK(stats.stats[0].mem_used == 0);
			CHECK(stats.stats[1].mem_used == 0);
			CHECK(stats.stats[2].mem_used == 0);
	#if GAIA_DEBUG
			CHECK(stats.stats[0].mem_requested == 0);
			CHECK(stats.stats[1].mem_requested == 0);
			CHECK(stats.stats[2].mem_requested == 0);
			CHECK(stats.stats[3].mem_requested == 0);
			CHECK(stats.stats[0].num_pages_empty == 0);
			CHECK(stats.stats[1].num_pages_empty == 0);
			CHECK(stats.stats[2].num_pages_empty == 0);
	#endif
		}
	}

	SUBCASE("stats track full and spill pages") {
		auto& alloc = ecs::ChunkAllocator::get();
		alloc.flush(true);
		alloc.verify();

		constexpr auto NBlocks = ecs::detail::MemoryPage::NBlocks;

		void* blocks[NBlocks + 1]{};
		GAIA_FOR(NBlocks) {
			blocks[i] = alloc.alloc(ecs::MaxMemoryBlockSize);
		}

		{
			const auto stats = alloc.stats();
			CHECK(stats.stats[3].num_pages == 1);
			CHECK(stats.stats[3].num_pages_free == 0);
	#if GAIA_DEBUG
			CHECK(stats.stats[3].num_pages_empty == 0);
	#endif
			CHECK(stats.stats[3].mem_total == (uint64_t)ecs::mem_block_size(3) * NBlocks);
			CHECK(stats.stats[3].mem_used == (uint64_t)ecs::mem_block_size(3) * NBlocks);
	#if GAIA_DEBUG
			CHECK(stats.stats[3].mem_requested == (uint64_t)ecs::mem_block_size(3) * NBlocks);
	#endif
		}

		blocks[NBlocks] = alloc.alloc(ecs::MaxMemoryBlockSize);
		alloc.verify();
		{
			const auto stats = alloc.stats();
			CHECK(stats.stats[3].num_pages == 2);
			CHECK(stats.stats[3].num_pages_free == 1);
	#if GAIA_DEBUG
			CHECK(stats.stats[3].num_pages_empty == 0);
	#endif
			CHECK(stats.stats[3].mem_total == (uint64_t)ecs::mem_block_size(3) * NBlocks * 2);
			CHECK(stats.stats[3].mem_used == (uint64_t)ecs::mem_block_size(3) * (NBlocks + 1));
	#if GAIA_DEBUG
			CHECK(stats.stats[3].mem_requested == (uint64_t)ecs::mem_block_size(3) * (NBlocks + 1));
	#endif
		}

		// Freeing a block from a full page should move it back to the free list.
		alloc.free(blocks[0]);
		blocks[0] = nullptr;
		alloc.verify();
		{
			const auto stats = alloc.stats();
			CHECK(stats.stats[3].num_pages == 2);
			CHECK(stats.stats[3].num_pages_free == 2);
	#if GAIA_DEBUG
			CHECK(stats.stats[3].num_pages_empty == 0);
	#endif
			CHECK(stats.stats[3].mem_used == (uint64_t)ecs::mem_block_size(3) * NBlocks);
	#if GAIA_DEBUG
			CHECK(stats.stats[3].mem_requested == (uint64_t)ecs::mem_block_size(3) * NBlocks);
	#endif
		}

		for (void* p: blocks) {
			if (p != nullptr)
				alloc.free(p);
		}
		alloc.verify();
		alloc.flush();

		{
			const auto stats = alloc.stats();
			CHECK(stats.stats[3].num_pages == 0);
			CHECK(stats.stats[3].num_pages_free == 0);
	#if GAIA_DEBUG
			CHECK(stats.stats[3].num_pages_empty == 0);
	#endif
			CHECK(stats.stats[3].mem_total == 0);
			CHECK(stats.stats[3].mem_used == 0);
	#if GAIA_DEBUG
			CHECK(stats.stats[3].mem_requested == 0);
	#endif
		}

		alloc.flush(true);
		{
			const auto stats = alloc.stats();
			CHECK(stats.stats[3].num_pages == 0);
			CHECK(stats.stats[3].num_pages_free == 0);
	#if GAIA_DEBUG
			CHECK(stats.stats[3].num_pages_empty == 0);
	#endif
			CHECK(stats.stats[3].mem_total == 0);
			CHECK(stats.stats[3].mem_used == 0);
	#if GAIA_DEBUG
			CHECK(stats.stats[3].mem_requested == 0);
	#endif
		}
	}

	#if GAIA_DEBUG
	SUBCASE("stats track requested bytes separately from size classes") {
		auto& alloc = ecs::ChunkAllocator::get();
		alloc.flush(true);

		void* p8k = alloc.alloc(64);
		void* p16k = alloc.alloc(ecs::MinMemoryBlockSize + 64);
		void* p32k = alloc.alloc(ecs::MinMemoryBlockSize * 2 + 64);

		{
			const auto stats = alloc.stats();
			CHECK(stats.stats[0].mem_used == ecs::mem_block_size(0));
			CHECK(stats.stats[1].mem_used == ecs::mem_block_size(1));
			CHECK(stats.stats[2].mem_used == ecs::mem_block_size(2));
			CHECK(stats.stats[0].mem_requested == 64);
			CHECK(stats.stats[1].mem_requested == ecs::MinMemoryBlockSize + 64);
			CHECK(stats.stats[2].mem_requested == ecs::MinMemoryBlockSize * 2 + 64);
		}

		alloc.free(p8k);
		alloc.free(p16k);
		alloc.free(p32k);
		alloc.flush(true);
	}
	#endif

	SUBCASE("allocated memory follows the block header of an aligned block") {
		auto& alloc = ecs::ChunkAllocator::get();
		alloc.flush(true);
		alloc.verify();

		// Chunk::chunk_header_size() relies on this placement to reserve the exact data area padding
		void* pChunkMem = alloc.alloc(ecs::MinMemoryBlockSize);
		CHECK((uintptr_t)pChunkMem % ecs::MemoryBlockAlignment == ecs::MemoryBlockUsableOffset);

		alloc.free(pChunkMem);
		alloc.verify();
		alloc.flush(true);
	}

	SUBCASE("allocator prefers partial pages over empty warm pages") {
		auto& alloc = ecs::ChunkAllocator::get();
		alloc.flush(true);
		alloc.verify();

		constexpr auto NBlocks = ecs::detail::MemoryPage::NBlocks;
		void* blocks[NBlocks + 1]{};
		GAIA_FOR(NBlocks) {
			blocks[i] = alloc.alloc(ecs::MaxMemoryBlockSize);
		}
		blocks[NBlocks] = alloc.alloc(ecs::MaxMemoryBlockSize);

		GAIA_FOR(NBlocks) {
			alloc.free(blocks[i]);
			blocks[i] = nullptr;
		}
		alloc.verify();

		{
			const auto stats = alloc.stats();
			CHECK(stats.stats[3].num_pages == 2);
			CHECK(stats.stats[3].num_pages_free == 2);
	#if GAIA_DEBUG
			CHECK(stats.stats[3].num_pages_empty == 1);
	#endif
		}

		void* extra = alloc.alloc(ecs::MaxMemoryBlockSize);
		{
			const auto stats = alloc.stats();
			CHECK(stats.stats[3].num_pages == 2);
			CHECK(stats.stats[3].num_pages_free == 2);
	#if GAIA_DEBUG
			CHECK(stats.stats[3].num_pages_empty == 1);
	#endif
			CHECK(stats.stats[3].mem_used == (uint64_t)ecs::mem_block_size(3) * 2);
		}

		alloc.free(blocks[NBlocks]);
		alloc.free(extra);
		alloc.verify();
		alloc.flush(true);
	}

	#if GAIA_DEBUG
	SUBCASE("freed blocks are poisoned and allocator verifies invariants") {
		auto& alloc = ecs::ChunkAllocator::get();
		alloc.flush(true);
		alloc.verify();

		void* p = alloc.alloc(128);
		auto* bytes = (const uint8_t*)p;
		alloc.free(p);
		alloc.verify();

		GAIA_FOR(32) {
			CHECK(bytes[i] == ecs::detail::MemoryPage::FreedBlockPattern);
		}

		alloc.flush(true);
		alloc.verify();
	}
	#endif

	// We do this mostly for code coverage
	{
		TestWorld twld;
		ecs::CommandBufferST cb(wld);
		auto mainEntity = wld.add();

		wld.add<Position>(mainEntity, {1, 2, 3});

		constexpr uint32_t M = 100000;
		(void)wld.copy_n(mainEntity, M);

		// delete all created entities
		auto q = wld.query().all<Position>();
		CHECK(q.count() == M + 1);
		q.each([&](ecs::Entity e) {
			cb.del(e);
		});

		cb.commit();
		wld.update();
		ecs::ChunkAllocator::get().flush();
	}

	// We do this just for code coverage.
	// Hide logging so it does not spam the results of unit testing.
	const auto logLevelBackup = util::g_logLevelMask;
	util::g_logLevelMask = 0;
	ecs::ChunkAllocator::get().diag();
	util::g_logLevelMask = logLevelBackup;
}
#endif

TEST_CASE("PagedAllocator") {
	using Alloc = mem::PagedAllocator<PagedAllocatorProbe, 64>;
	using Page = mem::MemoryPage<PagedAllocatorProbe, 64>;
	static_assert(Page::MemoryBlockBytes >= 64 + mem::MemoryBlockUsableOffset);
	auto& alloc = Alloc::get();
	alloc.flush();
	alloc.verify();

	void* p = alloc.alloc(0);
	CHECK(p != nullptr);
	CHECK((uintptr_t)p % mem::MemoryBlockAlignment == 0);

#if GAIA_DEBUG
	const auto* bytes = (const uint8_t*)p;
	auto* rawBlock = (uint8_t*)p - mem::MemoryBlockUsableOffset;
#endif

	alloc.free(p);
	alloc.verify();

#if GAIA_DEBUG
	GAIA_FOR(32) {
		CHECK(bytes[i] == mem::MemoryPage<PagedAllocatorProbe, 64>::FreedBlockPattern);
	}
	CHECK(
			(uintptr_t)mem::unaligned_ref<uintptr_t>{rawBlock} == mem::MemoryPage<PagedAllocatorProbe, 64>::FreedPageMarker);
#endif

	alloc.flush();
	alloc.verify();
}

TEST_CASE("SmallBlockAllocator") {
	SUBCASE("size class helpers cover the full range") {
		CHECK(mem::small_block_size_type(1) == 0);
		CHECK(mem::small_block_size_type(mem::SmallBlockAlignment) == 0);
		CHECK(mem::small_block_size_type(mem::SmallBlockAlignment + 1) == 1);
		CHECK(mem::small_block_size_type(mem::SmallBlockMaxSize) == mem::SmallBlockSizeTypeCount - 1);

		GAIA_FOR(mem::SmallBlockSizeTypeCount) {
			const auto expectedSize = (i + 1) * mem::SmallBlockGranularity;
			const auto classMin = i == 0 ? 1U : i * mem::SmallBlockGranularity + 1;
			CHECK(mem::small_block_size(i) == expectedSize);
			CHECK(mem::small_block_size_type(classMin) == i);
			CHECK(mem::small_block_size_type(expectedSize) == i);
		}
	}

	SUBCASE("allocations are aligned and same-class frees are reused") {
		auto& alloc = mem::SmallBlockAllocator::get();
		alloc.flush(true);
		alloc.verify();

		void* pSmall = alloc.alloc(1);
		void* pMid = alloc.alloc(128);
		void* pMax = alloc.alloc(mem::SmallBlockMaxSize);

		CHECK(pSmall != nullptr);
		CHECK(pMid != nullptr);
		CHECK(pMax != nullptr);
		CHECK((uintptr_t)pSmall % alignof(std::max_align_t) == 0);
		CHECK((uintptr_t)pMid % alignof(std::max_align_t) == 0);
		CHECK((uintptr_t)pMax % alignof(std::max_align_t) == 0);

		alloc.free(pSmall);
		alloc.free(pMax);
		alloc.free(pMid);
		alloc.verify();

		void* pMidReused = alloc.alloc(128);
		CHECK(pMidReused == pMid);
		alloc.free(pMidReused);

		alloc.flush(true);
		alloc.verify();
	}

	SUBCASE("stats report usage per size class") {
		auto& alloc = mem::SmallBlockAllocator::get();
		alloc.flush(true);
		alloc.verify();

		constexpr uint32_t NBlocks = mem::detail::SmallBlockPage::NBlocks;
		constexpr uint32_t SizeTypeSmall = mem::small_block_size_type(64);
		constexpr uint32_t SizeTypeLarge = mem::small_block_size_type(128);
		const uint64_t strideSmall = mem::detail::small_block_stride(SizeTypeSmall);
		const uint64_t strideLarge = mem::detail::small_block_stride(SizeTypeLarge);

		void* pSmall = alloc.alloc(64);
		void* pLarge = alloc.alloc(128);

		{
			const auto stats = alloc.stats();
			CHECK(stats.stats[SizeTypeSmall].num_pages == 1);
			CHECK(stats.stats[SizeTypeSmall].num_pages_free == 1);
			CHECK(stats.stats[SizeTypeSmall].mem_total == strideSmall * NBlocks);
			CHECK(stats.stats[SizeTypeSmall].mem_used == strideSmall);

			CHECK(stats.stats[SizeTypeLarge].num_pages == 1);
			CHECK(stats.stats[SizeTypeLarge].num_pages_free == 1);
			CHECK(stats.stats[SizeTypeLarge].mem_total == strideLarge * NBlocks);
			CHECK(stats.stats[SizeTypeLarge].mem_used == strideLarge);
#if GAIA_DEBUG
			CHECK(stats.stats[SizeTypeSmall].mem_requested == 64);
			CHECK(stats.stats[SizeTypeLarge].mem_requested == 128);
			CHECK(stats.stats[SizeTypeSmall].num_pages_empty == 0);
			CHECK(stats.stats[SizeTypeLarge].num_pages_empty == 0);
#endif
		}

		alloc.free(pSmall);
		alloc.free(pLarge);
		alloc.flush();
		alloc.verify();

		{
			const auto stats = alloc.stats();
			CHECK(stats.stats[SizeTypeSmall].num_pages == 0);
			CHECK(stats.stats[SizeTypeLarge].num_pages == 0);
			CHECK(stats.stats[SizeTypeSmall].num_pages_free == 0);
			CHECK(stats.stats[SizeTypeLarge].num_pages_free == 0);
			CHECK(stats.stats[SizeTypeSmall].mem_used == 0);
			CHECK(stats.stats[SizeTypeLarge].mem_used == 0);
#if GAIA_DEBUG
			CHECK(stats.stats[SizeTypeSmall].mem_requested == 0);
			CHECK(stats.stats[SizeTypeLarge].mem_requested == 0);
			CHECK(stats.stats[SizeTypeSmall].num_pages_empty == 0);
			CHECK(stats.stats[SizeTypeLarge].num_pages_empty == 0);
#endif
		}

		alloc.flush(true);
		alloc.verify();
	}

	SUBCASE("allocator spills to another page and prefers recycled blocks") {
		auto& alloc = mem::SmallBlockAllocator::get();
		alloc.flush(true);
		alloc.verify();

		constexpr uint32_t NBlocks = mem::detail::SmallBlockPage::NBlocks;
		void* blocks[NBlocks + 1]{};

		GAIA_FOR(NBlocks) {
			blocks[i] = alloc.alloc(128);
		}
		blocks[NBlocks] = alloc.alloc(128);
		alloc.verify();

		alloc.free(blocks[0]);
		const void* recycledPtr = blocks[0];
		blocks[0] = nullptr;
		alloc.verify();

		void* recycled = alloc.alloc(128);
		CHECK(recycled == recycledPtr);

		for (void*& p: blocks) {
			if (p != nullptr) {
				alloc.free(p);
				p = nullptr;
			}
		}
		alloc.free(recycled);
		alloc.flush(true);
		alloc.verify();
	}

	SUBCASE("flush releases empty pages by default") {
		auto& alloc = mem::SmallBlockAllocator::get();
		alloc.flush(true);
		alloc.verify();

		void* p = alloc.alloc(64);
		alloc.free(p);
		alloc.flush();
		alloc.verify();

		const auto stats = alloc.stats();
		constexpr auto sizeType = mem::small_block_size_type(64);
		CHECK(stats.stats[sizeType].num_pages == 0);
		CHECK(stats.stats[sizeType].mem_used == 0);

		void* pNew = alloc.alloc(64);
		CHECK(pNew != nullptr);
		alloc.free(pNew);

		alloc.flush(true);
		alloc.verify();
	}

	SUBCASE("diag is callable") {
		auto& alloc = mem::SmallBlockAllocator::get();
		alloc.flush(true);
		void* p = alloc.alloc(32);

		const auto logLevelBackup = util::g_logLevelMask;
		util::g_logLevelMask = 0;
		alloc.diag();
		util::g_logLevelMask = logLevelBackup;

		alloc.free(p);
		alloc.flush(true);
		alloc.verify();
	}

	SUBCASE("GAIA_USE_SMALLBLOCK routes supported objects through the allocator") {
		auto& alloc = mem::SmallBlockAllocator::get();
		alloc.flush(true);
		alloc.verify();

		constexpr auto SmallSizeType = mem::small_block_size_type((uint32_t)sizeof(SmallBlockMacroSmallObject));

		uint32_t smallDtors = 0;
		{
			auto* pObj = new SmallBlockMacroSmallObject(77, smallDtors);
			CHECK(pObj != nullptr);
			CHECK(pObj->value == 77);

			const auto stats = alloc.stats();
			CHECK(stats.stats[SmallSizeType].num_pages == 1);
			CHECK(stats.stats[SmallSizeType].mem_used != 0);

			delete pObj;
		}
		CHECK(smallDtors == 1);

		alloc.flush(true);
		alloc.verify();

		const auto emptyStats = alloc.stats();
		GAIA_FOR(mem::SmallBlockSizeTypeCount) {
			CHECK(emptyStats.stats[i].num_pages == 0);
			CHECK(emptyStats.stats[i].mem_used == 0);
		}
	}

	SUBCASE("ComponentCacheItem uses SmallBlockAllocator") {
		auto& alloc = mem::SmallBlockAllocator::get();
		alloc.flush(true);
		alloc.verify();

		ecs::ComponentDesc desc{};
		desc.name = util::str_view("TestComponent", 13);
		desc.size = 4;
		desc.alig = 4;

		constexpr auto sizeType = mem::small_block_size_type((uint32_t)sizeof(ecs::ComponentCacheItem));

		auto* pItem = ecs::ComponentCacheItem::create(ecs::Entity(1, 0), desc);
		CHECK(pItem != nullptr);

		{
			const auto stats = alloc.stats();
			CHECK(stats.stats[sizeType].num_pages == 1);
			CHECK(stats.stats[sizeType].mem_used != 0);
		}

		ecs::ComponentCacheItem::destroy(pItem);
		alloc.flush(true);
		alloc.verify();

		{
			const auto stats = alloc.stats();
			CHECK(stats.stats[sizeType].num_pages == 0);
			CHECK(stats.stats[sizeType].mem_used == 0);
		}
	}

	SUBCASE("GAIA_USE_SMALLBLOCK leaves array allocation on the generic allocator") {
		auto& alloc = mem::SmallBlockAllocator::get();
		alloc.flush(true);
		alloc.verify();

		SmallBlockMacroSmallObject* pObjs = new SmallBlockMacroSmallObject[4];
		CHECK(pObjs != nullptr);

		pObjs[0].value = 10;
		pObjs[1].value = 11;
		pObjs[2].value = 12;
		pObjs[3].value = 13;

		CHECK(pObjs[0].value == 10);
		CHECK(pObjs[3].value == 13);

		const auto stats = alloc.stats();
		GAIA_FOR(mem::SmallBlockSizeTypeCount) {
			CHECK(stats.stats[i].num_pages == 0);
			CHECK(stats.stats[i].mem_used == 0);
		}

		delete[] pObjs;
		alloc.flush(true);
		alloc.verify();
	}

#if GAIA_DEBUG
	SUBCASE("freed blocks are poisoned") {
		auto& alloc = mem::SmallBlockAllocator::get();
		alloc.flush(true);
		alloc.verify();

		void* p = alloc.alloc(64);
		const auto* bytes = (const uint8_t*)p;
		alloc.free(p);
		alloc.verify();

		GAIA_FOR(32) {
			CHECK(bytes[i] == mem::detail::SmallBlockPage::FreedBlockPattern);
		}

		alloc.flush(true);
		alloc.verify();
	}
#endif
}

#if GAIA_ALLOC_ARENA_LOCK
// Independent Worlds may mutate concurrently when the arena spinlock is on.
// Each thread still owns its World.
TEST_CASE("Independent Worlds can mutate concurrently") {
	constexpr int kThreads = 3;
	constexpr int kEntities = 256;
	std::atomic<int> ok{0};

	cnt::darray<std::thread> threads;
	threads.reserve(kThreads);
	for (int t = 0; t < kThreads; ++t) {
		threads.emplace_back([&, t] {
			ecs::World world;
			world.add<Position>();
			world.add<PositionSparse>();

			float sum = 0.f;
			for (int i = 0; i < kEntities; ++i) {
				auto e = world.add();
				world.add<Position>(e, {(float)i, (float)t, 0.f});
				world.add<PositionSparse>(e, {(float)i, 1.f, 2.f});
				sum += world.get<Position>(e).x;
			}

			CHECK(world.query().all<Position>().count() == (uint32_t)kEntities);
			CHECK(world.query().all<PositionSparse>().count() == (uint32_t)kEntities);
			CHECK(sum > 0.f);
			ok.fetch_add(1, std::memory_order_relaxed);
		});
	}

	for (auto& th: threads)
		th.join();

	CHECK(ok.load() == kThreads);
}
#endif

TEST_CASE("SmallFunc") {
	SUBCASE("stores small callables inline") {
		uint32_t value = 0;
		util::SmallFunc func([&]() {
			value = 42;
		});

		CHECK((bool)func);
		func();
		CHECK(value == 42);
	}

	SUBCASE("default construction and reset clear the wrapper") {
		util::SmallFunc func;
		CHECK(!(bool)func);

		uint32_t value = 0;
		func = [&]() {
			++value;
		};
		CHECK((bool)func);
		func();
		CHECK(value == 1);

		func.reset();
		CHECK(!(bool)func);
	}

	SUBCASE("reset destroys an inline callable exactly once") {
		uint32_t calls = 0;
		uint32_t dtors = 0;

		util::SmallFunc func(SmallFuncTrackedSmallCallable(calls, dtors));
		CHECK(dtors == 0);

		func();
		CHECK(calls == 1);
		func.reset();
		CHECK(dtors == 1);
		CHECK(!(bool)func);
	}

	SUBCASE("supports move-only callables") {
		uint32_t value = 0;
		util::SmallFunc func([ptr = std::make_unique<uint32_t>(7), &value]() mutable {
			value = *ptr;
			ptr.reset();
		});

		util::SmallFunc moved = GAIA_MOV(func);
		CHECK(!(bool)func);
		CHECK((bool)moved);

		moved();
		CHECK(value == 7);
	}

	SUBCASE("move assignment transfers inline callable ownership") {
		uint32_t calls = 0;
		uint32_t dtors = 0;

		util::SmallFunc src(SmallFuncTrackedSmallCallable(calls, dtors));
		util::SmallFunc dst;
		dst = GAIA_MOV(src);

		CHECK(!(bool)src);
		CHECK((bool)dst);

		dst();
		CHECK(calls == 1);

		dst.reset();
		CHECK(dtors == 1);
	}

	SUBCASE("spills larger callables to the small block allocator") {
		auto& alloc = mem::SmallBlockAllocator::get();
		alloc.flush(true);
		alloc.verify();

		uint32_t value = 0;
		util::SmallFunc func(SmallFuncLargeCallable{&value, {}});
#if GAIA_FUNC_WRAPPER_SMALLBLOCK
		{
			const auto stats = alloc.stats();
			const auto sizeType = mem::small_block_size_type(sizeof(SmallFuncLargeCallable));
			CHECK(stats.stats[sizeType].num_pages == 1);
		}
#endif

		func();
		CHECK(value == 1);

		func.reset();
		alloc.verify();

		void* p = alloc.alloc(sizeof(SmallFuncLargeCallable));
		CHECK(p != nullptr);
		alloc.free(p);
		alloc.flush(true);
		alloc.verify();
	}

	SUBCASE("destroying a spilled callable releases allocator storage exactly once") {
		auto& alloc = mem::SmallBlockAllocator::get();
		alloc.flush(true);
		alloc.verify();

		uint32_t calls = 0;
		uint32_t dtors = 0;
		{
			util::SmallFunc func(SmallFuncTrackedLargeCallable(calls, dtors));
#if GAIA_FUNC_WRAPPER_SMALLBLOCK
			const auto stats = alloc.stats();
			const auto sizeType = mem::small_block_size_type(sizeof(SmallFuncTrackedLargeCallable));
			CHECK(stats.stats[sizeType].num_pages == 1);
#endif

			func();
			CHECK(calls == 1);
			CHECK(dtors == 0);
		}
		CHECK(dtors == 1);

		void* p = alloc.alloc(sizeof(SmallFuncTrackedLargeCallable));
		CHECK(p != nullptr);
		alloc.free(p);
		alloc.flush(true);
		alloc.verify();
	}

	SUBCASE("oversized callables fall back to the default heap") {
		auto& alloc = mem::SmallBlockAllocator::get();
		alloc.flush(true);
		alloc.verify();

		uint32_t calls = 0;
		uint32_t dtors = 0;
		{
			util::SmallFunc func(SmallFuncTrackedHeapCallable(calls, dtors));
			func();
			CHECK(calls == 1);
			CHECK(dtors == 0);

			util::SmallFunc moved = GAIA_MOV(func);
			CHECK(!(bool)func);
			CHECK((bool)moved);

			moved();
			CHECK(calls == 2);
		}
		CHECK(dtors == 1);

		alloc.flush(true);
		alloc.verify();
	}

	SUBCASE("reassignment destroys the previous callable across inline and spilled storage") {
		uint32_t smallCalls = 0;
		uint32_t smallDtors = 0;
		uint32_t largeCalls = 0;
		uint32_t largeDtors = 0;

		util::SmallFunc func(SmallFuncTrackedSmallCallable(smallCalls, smallDtors));
		func = SmallFuncTrackedLargeCallable(largeCalls, largeDtors);
		CHECK(smallDtors == 1);
		CHECK(largeDtors == 0);

		func();
		CHECK(largeCalls == 1);

		func = []() {};
		CHECK(largeDtors == 1);
	}

	SUBCASE("CreateSmallFunc supports move-only lambdas in C++17 mode") {
		uint32_t value = 0;
		auto lambda = [ptr = std::make_unique<uint32_t>(11), &value]() {
			value = *ptr;
		};

		util::SmallFunc func = CreateSmallFunc(GAIA_MOV(lambda));
		CHECK((bool)func);
		func();
		CHECK(value == 11);
	}
}

TEST_CASE("MoveFunc") {
	SUBCASE("stores argument-bearing callables inline") {
		util::MoveFunc<int32_t(int32_t, int32_t)> func([](int32_t lhs, int32_t rhs) {
			return lhs + rhs + 4;
		});

		CHECK((bool)func);
		CHECK(func(3, 5) == 12);
	}

	SUBCASE("reset destroys an inline callable exactly once") {
		int32_t calls = 0;
		int32_t dtors = 0;

		util::MoveFunc<int32_t(int32_t, int32_t)> func(MoveFuncTrackedSmallCallable(calls, dtors, 3));
		CHECK(dtors == 0);
		CHECK(func(4, 5) == 12);
		CHECK(calls == 1);

		func.reset();
		CHECK(dtors == 1);
		CHECK(!(bool)func);
	}

	SUBCASE("supports move-only argument-bearing callables") {
		int32_t value = 0;
		util::MoveFunc<int32_t(int32_t)> func([ptr = std::make_unique<int32_t>(7), &value](int32_t arg) mutable {
			value = *ptr + arg;
			ptr.reset();
			return value;
		});

		util::MoveFunc<int32_t(int32_t)> moved = GAIA_MOV(func);
		CHECK(!(bool)func);
		CHECK((bool)moved);
		CHECK(moved(5) == 12);
		CHECK(value == 12);
	}

	SUBCASE("move assignment transfers inline callable ownership") {
		int32_t calls = 0;
		int32_t dtors = 0;

		util::MoveFunc<int32_t(int32_t, int32_t)> src(MoveFuncTrackedSmallCallable(calls, dtors, 1));
		util::MoveFunc<int32_t(int32_t, int32_t)> dst;
		dst = GAIA_MOV(src);

		CHECK(!(bool)src);
		CHECK((bool)dst);
		CHECK(dst(6, 2) == 9);
		CHECK(calls == 1);

		dst.reset();
		CHECK(dtors == 1);
	}

	SUBCASE("spills larger argument-bearing callables to the small block allocator") {
		auto& alloc = mem::SmallBlockAllocator::get();
		alloc.flush(true);
		alloc.verify();

		int32_t calls = 0;
		int32_t dtors = 0;
		{
			util::MoveFunc<int32_t(int32_t, int32_t)> func(MoveFuncTrackedLargeCallable(calls, dtors, 2));
#if GAIA_FUNC_WRAPPER_SMALLBLOCK
			const auto stats = alloc.stats();
			const auto sizeType = mem::small_block_size_type(sizeof(MoveFuncTrackedLargeCallable));
			CHECK(stats.stats[sizeType].num_pages == 1);
#endif

			CHECK(func(8, 1) == 11);
			CHECK(calls == 1);
			CHECK(dtors == 0);
		}
		CHECK(dtors == 1);

		void* p = alloc.alloc(sizeof(MoveFuncTrackedLargeCallable));
		CHECK(p != nullptr);
		alloc.free(p);
		alloc.flush(true);
		alloc.verify();
	}

	SUBCASE("oversized argument-bearing callables fall back to the default heap") {
		auto& alloc = mem::SmallBlockAllocator::get();
		alloc.flush(true);
		alloc.verify();

		int32_t calls = 0;
		int32_t dtors = 0;
		{
			util::MoveFunc<int32_t(int32_t, int32_t)> func(MoveFuncTrackedHeapCallable(calls, dtors, 5));
			CHECK(func(1, 2) == 8);
			CHECK(calls == 1);
			CHECK(dtors == 0);

			util::MoveFunc<int32_t(int32_t, int32_t)> moved = GAIA_MOV(func);
			CHECK(!(bool)func);
			CHECK((bool)moved);
			CHECK(moved(2, 3) == 10);
			CHECK(calls == 2);
		}
		CHECK(dtors == 1);

		alloc.flush(true);
		alloc.verify();
	}

	SUBCASE("reassignment destroys the previous callable across inline and spilled storage") {
		int32_t smallCalls = 0;
		int32_t smallDtors = 0;
		int32_t largeCalls = 0;
		int32_t largeDtors = 0;

		util::MoveFunc<int32_t(int32_t, int32_t)> func(MoveFuncTrackedSmallCallable(smallCalls, smallDtors, 1));
		func = MoveFuncTrackedLargeCallable(largeCalls, largeDtors, 2);
		CHECK(smallDtors == 1);
		CHECK(largeDtors == 0);

		CHECK(func(2, 6) == 10);
		CHECK(largeCalls == 1);

		func = [](int32_t lhs, int32_t rhs) {
			return lhs - rhs;
		};
		CHECK(largeDtors == 1);
		CHECK(func(9, 4) == 5);
	}
}

TEST_CASE("JobArgsFunc") {
	SUBCASE("stores range callbacks inline") {
		mt::JobArgsFunc func([](const mt::JobArgs& args) {
			CHECK(args.idxStart == 2);
			CHECK(args.idxEnd == 7);
		});

		CHECK((bool)func);
		func({2, 7});
	}

	SUBCASE("supports move-only range callbacks") {
		uint32_t value = 0;
		mt::JobArgsFunc func([ptr = std::make_unique<uint32_t>(9), &value](const mt::JobArgs& args) mutable {
			value = *ptr + args.idxStart + args.idxEnd;
			ptr.reset();
		});

		mt::JobArgsFunc moved = GAIA_MOV(func);
		CHECK(!(bool)func);
		CHECK((bool)moved);

		moved({2, 3});
		CHECK(value == 14);
	}

	SUBCASE("destroys spilled range callbacks exactly once") {
		struct TrackedLargeJobArgsCallable {
			uint32_t* pCalls = nullptr;
			uint32_t* pDtors = nullptr;
			uint8_t payload[128]{};

			TrackedLargeJobArgsCallable(uint32_t& calls, uint32_t& dtors): pCalls(&calls), pDtors(&dtors) {}
			TrackedLargeJobArgsCallable(TrackedLargeJobArgsCallable&& other) noexcept:
					pCalls(other.pCalls), pDtors(other.pDtors) {
				other.pCalls = nullptr;
				other.pDtors = nullptr;
			}
			TrackedLargeJobArgsCallable(const TrackedLargeJobArgsCallable&) = delete;
			TrackedLargeJobArgsCallable& operator=(TrackedLargeJobArgsCallable&&) = delete;
			TrackedLargeJobArgsCallable& operator=(const TrackedLargeJobArgsCallable&) = delete;
			~TrackedLargeJobArgsCallable() {
				if (pDtors != nullptr)
					++*pDtors;
			}

			void operator()(const mt::JobArgs& args) const {
				++*pCalls;
				CHECK(args.idxStart == 4);
				CHECK(args.idxEnd == 8);
			}
		};

		uint32_t calls = 0;
		uint32_t dtors = 0;
		{
			mt::JobArgsFunc func(TrackedLargeJobArgsCallable(calls, dtors));
			func({4, 8});
			CHECK(calls == 1);
			CHECK(dtors == 0);
		}
		CHECK(dtors == 1);
	}
}
