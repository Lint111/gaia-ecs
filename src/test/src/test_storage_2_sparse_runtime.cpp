#include "test_common.h"
#include "test_storage_shared.h"

namespace {
	void collect_ids(
			const ecs::World& world, ecs::Entity entity, cnt::darray<ecs::Entity>& out, ecs::EntityIdOptions options = {}) {
		out.clear();
		world.ids(
				entity,
				[&](ecs::Entity id) {
					out.push_back(id);
				},
				options);
	}

	GAIA_NODISCARD bool contains_id(const cnt::darray<ecs::Entity>& ids, ecs::Entity id) {
		return core::get_index(ids, id) != gaia::BadIndex;
	}

	void expect_unique_ids(const cnt::darray<ecs::Entity>& ids) {
		GAIA_FOR_((uint32_t)ids.size(), idx) {
			GAIA_FOR2_(idx + 1, (uint32_t)ids.size(), other) {
				CHECK(ids[idx] != ids[other]);
			}
		}
	}

	struct OverAlignedTag {};
	struct OverAlignedByte {
		uint8_t value;
	};
	struct alignas(16) OverAligned16 {
		float x, y, z, w;
	};
	GAIA_MSVC_WARNING_PUSH()
	GAIA_MSVC_WARNING_DISABLE(4324)
	struct alignas(64) OverAligned64 {
		uint32_t value;
	};
	struct alignas(std::max_align_t) OverAlignedSparse {
		GAIA_STORAGE(Sparse);
		uint32_t value;
	};
	GAIA_MSVC_WARNING_POP()

	bool is_aligned_to(const void* ptr, uintptr_t alig) {
		return (uintptr_t)ptr % alig == 0;
	}

	void expect_unique_direct_ids(const ecs::World& world, ecs::Entity entity, const cnt::darray<ecs::Entity>& ids) {
		expect_unique_ids(ids);
		GAIA_FOR_((uint32_t)ids.size(), idx) {
			CHECK(world.has_direct(entity, ids[idx]));
		}
	}
} // namespace

TEST_CASE("Sparse prefab instantiate copies sparse payload") {
	SparseTestWorld twld;

	const auto& compItem = wld.add<PositionSparse>();
	const auto prefab = wld.prefab();
	wld.add<PositionSparse>(prefab, {4.0f, 5.0f, 6.0f});

	const auto instance = wld.instantiate(prefab);

	CHECK(wld.has<PositionSparse>(instance));
	CHECK(wld.fetch(instance).pArchetype->has(compItem.entity));

	const auto& pos = wld.get<PositionSparse>(instance);
	CHECK(pos.x == doctest::Approx(4.0f));
	CHECK(pos.y == doctest::Approx(5.0f));
	CHECK(pos.z == doctest::Approx(6.0f));
}

TEST_CASE("Sparse prefab sync keeps copied sparse payload after prefab delete") {
	SparseTestWorld twld;

	const auto prefab = wld.prefab();
	wld.add<PositionSparse>(prefab, {4.0f, 5.0f, 6.0f});
	const auto instance = wld.instantiate(prefab);

	wld.del<PositionSparse>(prefab);
	CHECK(wld.sync(prefab) == 0);

	CHECK(wld.has<PositionSparse>(instance));
	const auto& pos = wld.get<PositionSparse>(instance);
	CHECK(pos.x == doctest::Approx(4.0f));
	CHECK(pos.y == doctest::Approx(5.0f));
	CHECK(pos.z == doctest::Approx(6.0f));
}

TEST_CASE("Chunk-backed query view keeps contiguous data access") {
	TestWorld twld;

	const auto e0 = wld.add();
	const auto e1 = wld.add();
	wld.add<Position>(e0, {1.0f, 2.0f, 3.0f});
	wld.add<Position>(e1, {4.0f, 5.0f, 6.0f});

	auto q = wld.query().all<Position>();
	uint32_t hits = 0;
	q.each([&](ecs::Iter& it) {
		auto posView = it.view<Position>();
		CHECK(posView.data() != nullptr);
		CHECK(posView.size() == 2);
		CHECK(posView.data()[0].x == doctest::Approx(1.0f));
		CHECK(posView.data()[1].x == doctest::Approx(4.0f));
		++hits;
	});
	CHECK(hits == 1);
}

TEST_CASE("Sparse query view does not expose contiguous data") {
	SparseTestWorld twld;

	const auto e = wld.add();
	wld.add<PositionSparse>(e, {1.0f, 2.0f, 3.0f});

	auto q = wld.query().all<PositionSparse>();
	uint32_t hits = 0;
	q.each([&](ecs::Iter& it) {
		auto posView = it.view_any<PositionSparse>();
		CHECK(posView.data() == nullptr);
		CHECK(posView.size() == 1);
		CHECK(posView[0].x == doctest::Approx(1.0f));
		CHECK(posView[0].y == doctest::Approx(2.0f));
		CHECK(posView[0].z == doctest::Approx(3.0f));
		++hits;
	});
	CHECK(hits == 1);
}

TEST_CASE("Chunk-backed sview_mut keeps contiguous data access") {
	TestWorld twld;

	const auto e0 = wld.add();
	const auto e1 = wld.add();
	wld.add<Position>(e0, {1.0f, 2.0f, 3.0f});
	wld.add<Position>(e1, {4.0f, 5.0f, 6.0f});

	auto q = wld.query().all<Position&>();
	uint32_t hits = 0;
	q.each([&](ecs::Iter& it) {
		auto posView = it.sview_mut<Position>();
		auto posTermView = it.sview_mut<Position>(0);
		CHECK(posView.data() != nullptr);
		CHECK(posTermView.data() != nullptr);
		CHECK(posView.data() == posTermView.data());
		CHECK(posView.size() == 2);
		CHECK(posTermView.size() == 2);

		posView[0].x += 10.0f;
		posTermView[1].x += 20.0f;
		++hits;
	});

	CHECK(hits == 1);
	CHECK(wld.get<Position>(e0).x == doctest::Approx(11.0f));
	CHECK(wld.get<Position>(e1).x == doctest::Approx(24.0f));
}

TEST_CASE("Sparse DontFragment runtime-registered component typed object access") {
	TestWorld twld;

	const auto& runtimeComp = add_runtime_component(
			wld, "Runtime_Sparse_Position", (uint32_t)sizeof(Position), ecs::DataStorageType::Sparse,
			(uint32_t)alignof(Position));
	wld.add(runtimeComp.entity, ecs::DontFragment);

	const auto e = wld.add();
	const auto* pArchetypeBefore = wld.fetch(e).pArchetype;

	wld.add(e, runtimeComp.entity, Position{7.0f, 8.0f, 9.0f});
	CHECK(wld.has(e, runtimeComp.entity));
	CHECK(wld.fetch(e).pArchetype == pArchetypeBefore);

	{
		auto posMut = wld.set<Position>(e, runtimeComp.entity);
		posMut = {10.0f, 11.0f, 12.0f};
	}

	const auto& pos = wld.get<Position>(e, runtimeComp.entity);
	CHECK(pos.x == doctest::Approx(10.0f));
	CHECK(pos.y == doctest::Approx(11.0f));
	CHECK(pos.z == doctest::Approx(12.0f));

	wld.del(e, runtimeComp.entity);
	CHECK_FALSE(wld.has(e, runtimeComp.entity));
	CHECK(wld.fetch(e).pArchetype == pArchetypeBefore);
}

TEST_CASE("Runtime DontFragment registration packs sized components as Sparse and empty ones as Table") {
	TestWorld twld;
	// Register straight into the component cache so no world-side latching can mask the packed storage mode.
	auto& cc = wld.comp_cache_mut();

	const auto& sized = add_runtime_component(
			cc, wld.add(), "Runtime_DontFragment_Packed_Position", (uint32_t)sizeof(Position),
			ecs::DataStorageType::DontFragment, (uint32_t)alignof(Position));
	CHECK(sized.comp.storage_type() == ecs::DataStorageType::Sparse);

	const auto& tag = add_runtime_component(
			cc, wld.add(), "Runtime_DontFragment_Packed_Tag", 0, ecs::DataStorageType::DontFragment, 1);
	CHECK(tag.comp.storage_type() == ecs::DataStorageType::Table);
}

TEST_CASE("Sparse runtime-registered component uses sparse storage and still fragments") {
	TestWorld twld;

	const auto& runtimeComp = add_runtime_component(
			wld, "Runtime_Sparse_Fragmenting_Position", (uint32_t)sizeof(Position), ecs::DataStorageType::Sparse,
			(uint32_t)alignof(Position));
	CHECK(wld.has(runtimeComp.entity, ecs::Sparse));

	const auto e = wld.add();
	const auto* pArchetypeBefore = wld.fetch(e).pArchetype;

	wld.add(e, runtimeComp.entity, Position{7.0f, 8.0f, 9.0f});
	CHECK(wld.has(e, runtimeComp.entity));
	CHECK(wld.fetch(e).pArchetype != pArchetypeBefore);
	CHECK(wld.fetch(e).pArchetype->has(runtimeComp.entity));

	{
		auto posMut = wld.set<Position>(e, runtimeComp.entity);
		posMut = {10.0f, 11.0f, 12.0f};
	}

	const auto& pos = wld.get<Position>(e, runtimeComp.entity);
	CHECK(pos.x == doctest::Approx(10.0f));
	CHECK(pos.y == doctest::Approx(11.0f));
	CHECK(pos.z == doctest::Approx(12.0f));

	wld.del(e, runtimeComp.entity);
	CHECK_FALSE(wld.has(e, runtimeComp.entity));
	CHECK(wld.fetch(e).pArchetype == pArchetypeBefore);
}

TEST_CASE("Runtime sparse mode drives add/has/get behavior") {
	TestWorld twld;

	const auto& fragComp = add_runtime_component(
			wld, "Runtime_Sparse_Mode_Frag", (uint32_t)sizeof(Position), ecs::DataStorageType::Sparse,
			(uint32_t)alignof(Position));
	const auto& nonFragComp = add_runtime_component(
			wld, "Runtime_Sparse_Mode_NonFrag", (uint32_t)sizeof(Position), ecs::DataStorageType::Sparse,
			(uint32_t)alignof(Position));
	wld.add(nonFragComp.entity, ecs::DontFragment);

	const auto e = wld.add();
	const auto* pArchetypeBefore = wld.fetch(e).pArchetype;

	wld.add(e, fragComp.entity, Position{1.0f, 2.0f, 3.0f});
	wld.add(e, nonFragComp.entity, Position{4.0f, 5.0f, 6.0f});

	CHECK(wld.has(e, fragComp.entity));
	CHECK(wld.has(e, nonFragComp.entity));
	CHECK(wld.fetch(e).pArchetype != pArchetypeBefore);
	CHECK(wld.fetch(e).pArchetype->has(fragComp.entity));
	CHECK_FALSE(wld.fetch(e).pArchetype->has(nonFragComp.entity));

	const auto& fragPos = wld.get<Position>(e, fragComp.entity);
	CHECK(fragPos.x == doctest::Approx(1.0f));
	CHECK(fragPos.y == doctest::Approx(2.0f));
	CHECK(fragPos.z == doctest::Approx(3.0f));

	const auto& nonFragPos = wld.get<Position>(e, nonFragComp.entity);
	CHECK(nonFragPos.x == doctest::Approx(4.0f));
	CHECK(nonFragPos.y == doctest::Approx(5.0f));
	CHECK(nonFragPos.z == doctest::Approx(6.0f));
}

TEST_CASE("Sparse copy keeps frag and non-frag payloads") {
	TestWorld twld;

	const auto& fragComp = add_runtime_component(
			wld, "Runtime_Sparse_Copy_Frag", (uint32_t)sizeof(Position), ecs::DataStorageType::Sparse,
			(uint32_t)alignof(Position));
	const auto& nonFragComp = add_runtime_component(
			wld, "Runtime_Sparse_Copy_NonFrag", (uint32_t)sizeof(Position), ecs::DataStorageType::Sparse,
			(uint32_t)alignof(Position));
	wld.add(nonFragComp.entity, ecs::DontFragment);

	const auto src = wld.add();
	wld.add(src, fragComp.entity, Position{1.0f, 2.0f, 3.0f});
	wld.add(src, nonFragComp.entity, Position{4.0f, 5.0f, 6.0f});

	const auto dst = wld.copy(src);
	CHECK(wld.has(dst, fragComp.entity));
	CHECK(wld.has(dst, nonFragComp.entity));
	CHECK(wld.fetch(dst).pArchetype->has(fragComp.entity));
	CHECK_FALSE(wld.fetch(dst).pArchetype->has(nonFragComp.entity));

	{
		auto pos = wld.set<Position>(src, fragComp.entity);
		pos = {10.0f, 11.0f, 12.0f};
	}
	{
		auto pos = wld.set<Position>(src, nonFragComp.entity);
		pos = {13.0f, 14.0f, 15.0f};
	}

	const auto& fragPos = wld.get<Position>(dst, fragComp.entity);
	CHECK(fragPos.x == doctest::Approx(1.0f));
	CHECK(fragPos.y == doctest::Approx(2.0f));
	CHECK(fragPos.z == doctest::Approx(3.0f));

	const auto& nonFragPos = wld.get<Position>(dst, nonFragComp.entity);
	CHECK(nonFragPos.x == doctest::Approx(4.0f));
	CHECK(nonFragPos.y == doctest::Approx(5.0f));
	CHECK(nonFragPos.z == doctest::Approx(6.0f));
}

TEST_CASE("Runtime-registered table component can opt into sparse storage via trait") {
	TestWorld twld;

	const auto& runtimeComp = add_runtime_component(
			wld, "Runtime_Table_Position_Becomes_Sparse", (uint32_t)sizeof(Position), ecs::DataStorageType::Table,
			(uint32_t)alignof(Position));
	CHECK(runtimeComp.comp.storage_type() == ecs::DataStorageType::Table);
	CHECK_FALSE(wld.has(runtimeComp.entity, ecs::Sparse));

	wld.add(runtimeComp.entity, ecs::Sparse);
	CHECK(runtimeComp.comp.storage_type() == ecs::DataStorageType::Sparse);
	CHECK(wld.has(runtimeComp.entity, ecs::Sparse));
	CHECK(wld.component_uses_sparse_storage(runtimeComp.entity));

	const auto e = wld.add();
	const auto* pArchetypeBefore = wld.fetch(e).pArchetype;

	wld.add(e, runtimeComp.entity, Position{7.0f, 8.0f, 9.0f});
	CHECK(wld.has(e, runtimeComp.entity));
	CHECK(wld.fetch(e).pArchetype != pArchetypeBefore);
	CHECK(wld.fetch(e).pArchetype->has(runtimeComp.entity));

	const auto& pos = wld.get<Position>(e, runtimeComp.entity);
	CHECK(pos.x == doctest::Approx(7.0f));
	CHECK(pos.y == doctest::Approx(8.0f));
	CHECK(pos.z == doctest::Approx(9.0f));
}

TEST_CASE("DontFragment runtime-registered table component typed object access") {
	TestWorld twld;

	const auto& runtimeComp = add_runtime_component(
			wld, "Runtime_Table_Position", (uint32_t)sizeof(Position), ecs::DataStorageType::Table,
			(uint32_t)alignof(Position));
	wld.add(runtimeComp.entity, ecs::DontFragment);
	CHECK(runtimeComp.comp.storage_type() == ecs::DataStorageType::Sparse);
	CHECK(wld.component_uses_sparse_storage(runtimeComp.entity));

	const auto e = wld.add();
	const auto* pArchetypeBefore = wld.fetch(e).pArchetype;

	wld.add(e, runtimeComp.entity, Position{7.0f, 8.0f, 9.0f});
	CHECK(wld.has(e, runtimeComp.entity));
	CHECK(wld.fetch(e).pArchetype == pArchetypeBefore);
	CHECK_FALSE(wld.fetch(e).pArchetype->has(runtimeComp.entity));

	{
		auto posMut = wld.set<Position>(e, runtimeComp.entity);
		posMut = {10.0f, 11.0f, 12.0f};
	}

	const auto& pos = wld.get<Position>(e, runtimeComp.entity);
	CHECK(pos.x == doctest::Approx(10.0f));
	CHECK(pos.y == doctest::Approx(11.0f));
	CHECK(pos.z == doctest::Approx(12.0f));

	wld.del(e, runtimeComp.entity);
	CHECK_FALSE(wld.has(e, runtimeComp.entity));
	CHECK(wld.fetch(e).pArchetype == pArchetypeBefore);
}

TEST_CASE("Typed component accessors route table and sparse storage") {
	auto run = [](auto value, bool pairRecord = false) {
		using T = decltype(value);
		TestWorld twld;
		const auto component = wld.add<T>().entity;
		auto entity = ecs::EntityBad;
		if (pairRecord) {
			const auto relation = wld.add();
			const auto target = wld.add();
			const auto pair = ecs::Pair(relation, target);
			wld.add(wld.add(), pair);
			entity = pair;
		} else {
			entity = wld.add();
		}
		value.x = 1.0f;
		wld.add<T>(entity, value);

		uint32_t setHits = 0;
		float expectedValue = 5.0f;
		wld.observer().event(ecs::ObserverEvent::OnSet).all<T>().on_each([&](ecs::Entity changed) {
			CHECK(changed == entity);
			CHECK(wld.get<T>(changed).x == doctest::Approx(expectedValue));
			++setHits;
		});
		auto query = wld.query().all<T>().template changed<T>();
		expect_changed_consume_exact(query, {entity});

		const auto getter = wld.acc(entity);
		auto setter = wld.acc_mut(entity);
		CHECK(&getter.template get<T>() == &wld.get<T>(entity));
		CHECK(&setter.template get<T>() == &getter.template get<T>(component));
		setter.template mut<T>().x = 2.0f;
		CHECK(getter.template get<T>().x == doctest::Approx(2.0f));
		setter.template smut<T>().x = 3.0f;
		CHECK(getter.template get<T>().x == doctest::Approx(3.0f));
		value.x = 4.0f;
		CHECK(&setter.template sset<T>(value) == &setter);
		CHECK(getter.template get<T>().x == doctest::Approx(4.0f));
		CHECK(setHits == 0);
		expect_changed_consume_exact(query, {});

		value.x = expectedValue;
		CHECK(&setter.template set<T>(value) == &setter);
		CHECK(getter.template get<T>().x == doctest::Approx(expectedValue));
		CHECK(setHits == 1);
		if constexpr (ecs::uses_ct_sparse_storage_v<T>) {
			expect_changed_consume_exact(query, {entity});
			expect_changed_consume_exact(query, {});
		}

		expectedValue = 6.0f;
		value.x = expectedValue;
		setter.template set<T>(GAIA_MOV(value));
		CHECK(getter.template get<T>().x == doctest::Approx(expectedValue));
		CHECK(setHits == 2);
		if constexpr (ecs::uses_ct_sparse_storage_v<T>)
			expect_changed_consume_exact(query, {entity});
	};

	SUBCASE("table") {
		run(Position{});
	}
	SUBCASE("fragmenting sparse") {
		run(PositionSparse{});
	}
	SUBCASE("non-fragmenting sparse") {
		run(DontFragmentPayload{});
	}
	SUBCASE("sparse component on an exact pair record") {
		run(DontFragmentPayload{}, true);
	}
}

TEST_CASE("Typed component accessors route sparse relationship payloads") {
	TestWorld twld;
	using PairType = ecs::pair<PositionSparse, Position>;
	const auto relation = wld.add<PositionSparse>().entity;
	const auto target = wld.add<Position>().entity;
	const auto pair = ecs::Pair(relation, target);
	const auto entity = wld.add();
	wld.add<PositionSparse>(entity, pair, {1.0f, 2.0f, 3.0f});
	uint32_t setHits = 0;
	wld.observer().event(ecs::ObserverEvent::OnSet).all(pair).on_each([&](ecs::Entity changed) {
		CHECK(changed == entity);
		CHECK(wld.get<PairType>(changed).x == doctest::Approx(5.0f));
		++setHits;
	});

	const auto getter = wld.acc(entity);
	auto setter = wld.acc_mut(entity);
	CHECK(getter.get<PairType>().x == doctest::Approx(1.0f));
	setter.mut<PairType>().x = 2.0f;
	setter.smut<PairType>().x = 3.0f;
	setter.sset<PairType>({4.0f, 2.0f, 3.0f});
	CHECK(getter.get<PairType>().x == doctest::Approx(4.0f));
	CHECK(setHits == 0);
	setter.set<PairType>({5.0f, 2.0f, 3.0f});
	CHECK(getter.get<PairType>().x == doctest::Approx(5.0f));
	CHECK(setHits == 1);
}

TEST_CASE("Runtime-registered component accessor object setter paths") {
	TestWorld twld;

	const auto& runtimeTableComp = add_runtime_component(
			wld, "Runtime_Table_Position_Setter", (uint32_t)sizeof(Position), ecs::DataStorageType::Table,
			(uint32_t)alignof(Position));
	const auto& runtimeSparseComp = add_runtime_component(
			wld, "Runtime_Sparse_Position_Setter", (uint32_t)sizeof(Position), ecs::DataStorageType::Sparse,
			(uint32_t)alignof(Position));
	wld.add(runtimeSparseComp.entity, ecs::DontFragment);

	const auto e = wld.add();
	wld.add(e, runtimeTableComp.entity, Position{1.0f, 2.0f, 3.0f});
	wld.add(e, runtimeSparseComp.entity, Position{4.0f, 5.0f, 6.0f});

	auto setter = wld.acc_mut(e);
	setter.set<Position>(runtimeTableComp.entity, Position{7.0f, 8.0f, 9.0f});
	setter.sset<Position>(runtimeTableComp.entity, Position{10.0f, 11.0f, 12.0f});
	setter.set<Position>(runtimeSparseComp.entity, Position{13.0f, 14.0f, 15.0f});
	setter.sset<Position>(runtimeSparseComp.entity, Position{16.0f, 17.0f, 18.0f});

	const auto getter = wld.acc(e);
	const auto& tablePos = getter.get<Position>(runtimeTableComp.entity);
	CHECK(tablePos.x == doctest::Approx(10.0f));
	CHECK(tablePos.y == doctest::Approx(11.0f));
	CHECK(tablePos.z == doctest::Approx(12.0f));

	const auto& sparsePos = getter.get<Position>(runtimeSparseComp.entity);
	CHECK(sparsePos.x == doctest::Approx(16.0f));
	CHECK(sparsePos.y == doctest::Approx(17.0f));
	CHECK(sparsePos.z == doctest::Approx(18.0f));
}

TEST_CASE("Sparse DontFragment runtime-registered component is removed on entity delete") {
	TestWorld twld;

	const auto& runtimeComp = add_runtime_component(
			wld, "Runtime_Sparse_Position_Delete", (uint32_t)sizeof(Position), ecs::DataStorageType::Sparse,
			(uint32_t)alignof(Position));
	wld.add(runtimeComp.entity, ecs::DontFragment);

	const auto e = wld.add();
	wld.add(e, runtimeComp.entity, Position{1.0f, 2.0f, 3.0f});
	CHECK(wld.has(e, runtimeComp.entity));

	wld.del(e);
	wld.update();

	CHECK_FALSE(wld.has(e));
}

TEST_CASE("Clear removes table and sparse component state") {
	SparseTestWorld twld;

	const auto e = wld.add();
	wld.add<PositionSparse>(e, {4.0f, 5.0f, 6.0f});
	wld.add<Rotation>(e, {7.0f, 8.0f, 9.0f, 10.0f});

	CHECK(wld.has<PositionSparse>(e));
	CHECK(wld.has<Rotation>(e));

	wld.clear(e);

	CHECK(wld.has(e));
	CHECK_FALSE(wld.has<PositionSparse>(e));
	CHECK_FALSE(wld.has<Rotation>(e));

	wld.add<PositionSparse>(e);

	{
		auto posSparse = wld.set<PositionSparse>(e);
		posSparse = {14.0f, 15.0f, 16.0f};
	}

	CHECK(wld.get<PositionSparse>(e).x == doctest::Approx(14.0f));
}

TEST_CASE("Clear removes non-fragmenting sparse component state") {
	SparseTestWorld twld;
	const auto& compItem = wld.add<PositionSparse>();
	wld.add(compItem.entity, ecs::DontFragment);

	const auto entity = wld.add();
	const auto* pArchetype = wld.fetch(entity).pArchetype;
	wld.add<PositionSparse>(entity, {1.0f, 2.0f, 3.0f});
	CHECK(wld.has<PositionSparse>(entity));
	CHECK(wld.fetch(entity).pArchetype == pArchetype);

	wld.clear(entity);
	CHECK(wld.has(entity));
	CHECK_FALSE(wld.has<PositionSparse>(entity));
	CHECK(wld.fetch(entity).pArchetype == pArchetype);

	wld.add<PositionSparse>(entity, {4.0f, 5.0f, 6.0f});
	CHECK(wld.has<PositionSparse>(entity));
	CHECK(wld.get<PositionSparse>(entity).x == doctest::Approx(4.0f));
}

TEST_CASE("Command buffer sparse lifecycle does not leak across recycled entity slots") {
	SparseTestWorld twld;

	const auto entity = wld.add();
	ecs::CommandBufferST commandBuffer(wld);
	commandBuffer.add<PositionSparse>(entity, {1.0f, 2.0f, 3.0f});
	commandBuffer.commit();

	CHECK(wld.has<PositionSparse>(entity));
	CHECK(wld.get<PositionSparse>(entity).x == doctest::Approx(1.0f));

	commandBuffer.set<PositionSparse>(entity, {10.0f, 11.0f, 12.0f});
	commandBuffer.commit();
	CHECK(wld.get<PositionSparse>(entity).x == doctest::Approx(10.0f));

	commandBuffer.del<PositionSparse>(entity);
	commandBuffer.commit();
	CHECK_FALSE(wld.has<PositionSparse>(entity));

	wld.add<PositionSparse>(entity, {4.0f, 5.0f, 6.0f});
	wld.del(entity);
	wld.update();

	const auto recycled = wld.add();
	CHECK(recycled.id() == entity.id());
	CHECK(recycled.gen() != entity.gen());
	CHECK_FALSE(wld.has<PositionSparse>(recycled));

	commandBuffer.add<PositionSparse>(recycled, {7.0f, 8.0f, 9.0f});
	commandBuffer.commit();
	CHECK(wld.has<PositionSparse>(recycled));
	CHECK(wld.get<PositionSparse>(recycled).x == doctest::Approx(7.0f));
}

TEST_CASE("Command buffer table payload replay addresses exact pair records") {
	TestWorld twld;
	(void)wld.add<Position>();
	const auto relation = wld.add();
	const auto target = wld.add();
	const auto owner = wld.add();
	const auto pair = ecs::Pair(relation, target);
	wld.add(owner, pair);

	ecs::CommandBufferST commandBuffer(wld);
	commandBuffer.add<Position>(pair, Position{1.0f, 2.0f, 3.0f});
	commandBuffer.commit();
	CHECK(wld.has<Position>(pair));
	CHECK_FALSE(wld.has<Position>(relation));
	CHECK(wld.get<Position>(pair).x == doctest::Approx(1.0f));

	commandBuffer.set<Position>(pair, Position{4.0f, 5.0f, 6.0f});
	commandBuffer.commit();
	CHECK(wld.get<Position>(pair).x == doctest::Approx(4.0f));
	CHECK(wld.get<Position>(pair).y == doctest::Approx(5.0f));
	CHECK(wld.get<Position>(pair).z == doctest::Approx(6.0f));

	commandBuffer.del<Position>(pair);
	commandBuffer.commit();
	CHECK_FALSE(wld.has<Position>(pair));
	CHECK_FALSE(wld.has<Position>(relation));
}

TEST_CASE("Command buffer sparse payload replay addresses exact pair records") {
	SparseTestWorld twld;
	const auto relation = wld.add();
	const auto target = wld.add();
	const auto owner = wld.add();
	const auto pair = ecs::Pair(relation, target);
	wld.add(owner, pair);

	ecs::CommandBufferST commandBuffer(wld);
	commandBuffer.add<PositionSparse>(pair, PositionSparse{1.0f, 2.0f, 3.0f});
	commandBuffer.commit();
	CHECK(wld.has<PositionSparse>(pair));
	CHECK_FALSE(wld.has<PositionSparse>(relation));
	CHECK(wld.get<PositionSparse>(pair).x == doctest::Approx(1.0f));

	commandBuffer.set<PositionSparse>(pair, PositionSparse{4.0f, 5.0f, 6.0f});
	commandBuffer.commit();
	CHECK(wld.get<PositionSparse>(pair).x == doctest::Approx(4.0f));
	CHECK(wld.get<PositionSparse>(pair).y == doctest::Approx(5.0f));
	CHECK(wld.get<PositionSparse>(pair).z == doctest::Approx(6.0f));
	CHECK_FALSE(wld.has<PositionSparse>(relation));

	commandBuffer.del<PositionSparse>(pair);
	commandBuffer.commit();
	CHECK_FALSE(wld.has<PositionSparse>(pair));
	CHECK_FALSE(wld.has<PositionSparse>(relation));
}

TEST_CASE("Command buffer delays entity deletion until relationship replay finishes") {
	auto run = [](bool targetBeforeSource) {
		TestWorld twld;
		const auto relation = wld.add();
		ecs::Entity source;
		ecs::Entity target;
		if (targetBeforeSource) {
			target = wld.add();
			source = wld.add();
		} else {
			source = wld.add();
			target = wld.add();
		}
		const auto pair = ecs::Pair(relation, target);

		ecs::CommandBufferST commandBuffer(wld);
		commandBuffer.del(target);
		commandBuffer.add(source, pair);
		commandBuffer.commit();

		CHECK_FALSE(wld.has(target));
		CHECK(wld.has(source));
		CHECK_FALSE(wld.has(source, pair));
		CHECK(wld.target(source, relation) == ecs::EntityBad);
	};

	SUBCASE("target id sorts before source id") {
		run(true);
	}
	SUBCASE("source id sorts before target id") {
		run(false);
	}
}

TEST_CASE("Changed filters track direct and buffered sparse writes") {
	SUBCASE("fragmenting sparse storage") {
		SparseTestWorld twld;
		const auto entity = wld.add();
		wld.add<PositionSparse>(entity, {1.0f, 2.0f, 3.0f});

		auto query = wld.query().all<PositionSparse>().changed<PositionSparse>();
		expect_changed_consume_exact(query, {entity});

		wld.set<PositionSparse>(entity) = {4.0f, 5.0f, 6.0f};
		expect_changed_consume_exact(query, {entity});

		ecs::CommandBufferST commandBuffer(wld);
		commandBuffer.set<PositionSparse>(entity, {7.0f, 8.0f, 9.0f});
		commandBuffer.commit();
		expect_changed_consume_exact(query, {entity});
	}

	SUBCASE("non-fragmenting sparse storage") {
		SparseTestWorld twld;
		const auto& compItem = wld.add<PositionSparse>();
		wld.add(compItem.entity, ecs::DontFragment);
		const auto entity = wld.add();
		wld.add<PositionSparse>(entity, {1.0f, 2.0f, 3.0f});

		auto query = wld.query().all<PositionSparse>().changed<PositionSparse>();
		expect_changed_consume_exact(query, {entity});

		wld.set<PositionSparse>(entity) = {4.0f, 5.0f, 6.0f};
		expect_changed_consume_exact(query, {entity});

		ecs::CommandBufferST commandBuffer(wld);
		commandBuffer.set<PositionSparse>(entity, {7.0f, 8.0f, 9.0f});
		commandBuffer.commit();
		expect_changed_consume_exact(query, {entity});
	}
}

TEST_CASE("EntityContainer cached entity slot across row swap and archetype move") {
	TestWorld twld;

	const auto targetA = wld.add();
	const auto targetB = wld.add();
	const auto sourceA = wld.add();
	const auto sourceB = wld.add();

	wld.child(sourceA, targetA);
	wld.child(sourceB, targetB);

	const auto* pTargetBBefore = wld.fetch(targetB).pEntity;
	CHECK(pTargetBBefore != nullptr);
	if (pTargetBBefore != nullptr)
		CHECK(*pTargetBBefore == targetB);
	CHECK(wld.target(sourceB, ecs::ChildOf) == targetB);

	wld.del(targetA);

	const auto& targetBAfterDelete = wld.fetch(targetB);
	CHECK(targetBAfterDelete.pEntity != nullptr);
	if (targetBAfterDelete.pEntity != nullptr)
		CHECK(*targetBAfterDelete.pEntity == targetB);
	CHECK(wld.target(sourceB, ecs::ChildOf) == targetB);

	wld.add<Position>(targetB, {1.0f, 2.0f, 3.0f});

	const auto& targetBAfterMove = wld.fetch(targetB);
	CHECK(targetBAfterMove.pEntity != nullptr);
	if (targetBAfterMove.pEntity != nullptr)
		CHECK(*targetBAfterMove.pEntity == targetB);
	CHECK(wld.target(sourceB, ecs::ChildOf) == targetB);
}

TEST_CASE("World set writes back when the proxy finishes") {
	SparseTestWorld twld;

	SUBCASE("chunk-backed component") {
		const auto e = wld.add();
		wld.add<Position>(e, {1.0f, 2.0f, 3.0f});

		{
			auto pos = wld.set<Position>(e);
			pos.x = 10.0f;
			pos.y = 11.0f;
			pos.z = 12.0f;

			const auto& current = wld.get<Position>(e);
			CHECK(current.x == doctest::Approx(1.0f));
			CHECK(current.y == doctest::Approx(2.0f));
			CHECK(current.z == doctest::Approx(3.0f));
		}

		const auto& updated = wld.get<Position>(e);
		CHECK(updated.x == doctest::Approx(10.0f));
		CHECK(updated.y == doctest::Approx(11.0f));
		CHECK(updated.z == doctest::Approx(12.0f));
	}

	SUBCASE("sparse component") {
		const auto e = wld.add();
		wld.add<PositionSparse>(e, {4.0f, 5.0f, 6.0f});

		{
			auto pos = wld.set<PositionSparse>(e);
			pos.x = 14.0f;
			pos.y = 15.0f;
			pos.z = 16.0f;

			const auto& current = wld.get<PositionSparse>(e);
			CHECK(current.x == doctest::Approx(4.0f));
			CHECK(current.y == doctest::Approx(5.0f));
			CHECK(current.z == doctest::Approx(6.0f));
		}

		const auto& updated = wld.get<PositionSparse>(e);
		CHECK(updated.x == doctest::Approx(14.0f));
		CHECK(updated.y == doctest::Approx(15.0f));
		CHECK(updated.z == doctest::Approx(16.0f));
	}
}

TEST_CASE("World ids enumeration") {
	SparseTestWorld twld;

	const auto position = wld.add<Position>().entity;
	const auto sparse = wld.add<PositionSparse>().entity;
	const auto emptyTag = wld.add<DontFragmentEmptyTag>().entity;
	const auto payload = wld.add<DontFragmentPayload>().entity;
	const auto relation = wld.add();
	const auto target = wld.add();
	const auto fragmentingPair = ecs::Pair(relation, target);
	const auto parent = wld.add();
	const auto childParent = wld.add();

	SUBCASE("empty entity has no direct ids") {
		const auto e = wld.add();
		cnt::darray<ecs::Entity> ids;
		collect_ids(wld, e, ids);
		CHECK(ids.empty());
		expect_unique_direct_ids(wld, e, ids);
	}

	SUBCASE("complete direct type across storage kinds") {
		const auto e = wld.add();
		wld.add<Position>(e, {1.0f, 2.0f, 3.0f});
		wld.add<PositionSparse>(e, {4.0f, 5.0f, 6.0f});
		wld.add<DontFragmentEmptyTag>(e);
		wld.add<DontFragmentPayload>(e, {7.0f});
		wld.add(e, fragmentingPair);
		wld.parent(e, parent);
		wld.child(e, childParent);
		wld.name(e, "ids_inspector");

		cnt::darray<ecs::Entity> ids;
		collect_ids(wld, e, ids);
		expect_unique_direct_ids(wld, e, ids);

		const auto archIds = wld.fetch(e).pArchetype->ids_view();
		CHECK(ids.size() == archIds.size() + 3);
		GAIA_FOR((uint32_t)archIds.size()) {
			CHECK(ids[i] == archIds[i]);
		}

		CHECK(contains_id(ids, position));
		CHECK(contains_id(ids, sparse));
		CHECK(contains_id(ids, emptyTag));
		CHECK(contains_id(ids, payload));
		CHECK(contains_id(ids, (ecs::Entity)fragmentingPair));
		CHECK(contains_id(ids, (ecs::Entity)ecs::Pair(ecs::Parent, parent)));
		CHECK(contains_id(ids, (ecs::Entity)ecs::Pair(ecs::ChildOf, childParent)));
		CHECK(contains_id(ids, ecs::GAIA_ID(EntityDesc)));

		CHECK(wld.fetch(e).pArchetype->has(position));
		CHECK(wld.fetch(e).pArchetype->has(sparse));
		CHECK(wld.fetch(e).pArchetype->has((ecs::Entity)fragmentingPair));
		CHECK(wld.fetch(e).pArchetype->has((ecs::Entity)ecs::Pair(ecs::ChildOf, childParent)));
		CHECK_FALSE(wld.fetch(e).pArchetype->has(emptyTag));
		CHECK_FALSE(wld.fetch(e).pArchetype->has(payload));
		CHECK_FALSE(wld.fetch(e).pArchetype->has((ecs::Entity)ecs::Pair(ecs::Parent, parent)));

		uint32_t visited = 0;
		wld.ids_if(e, [&](ecs::Entity id) {
			++visited;
			(void)id;
			return visited < 2;
		});
		CHECK(visited == 2);

		wld.del<DontFragmentEmptyTag>(e);
		wld.del(e, ecs::Pair(ecs::Parent, parent));
		collect_ids(wld, e, ids);
		expect_unique_direct_ids(wld, e, ids);
		CHECK_FALSE(contains_id(ids, emptyTag));
		CHECK_FALSE(contains_id(ids, (ecs::Entity)ecs::Pair(ecs::Parent, parent)));
		CHECK(contains_id(ids, payload));
	}

	SUBCASE("EntityIdOptions restrict storage and kind") {
		const auto e = wld.add();
		wld.add<Position>(e, {1.0f, 2.0f, 3.0f});
		wld.add<PositionSparse>(e, {4.0f, 5.0f, 6.0f});
		wld.add<DontFragmentEmptyTag>(e);
		wld.add<DontFragmentPayload>(e, {7.0f});
		wld.add(e, fragmentingPair);
		wld.parent(e, parent);
		wld.child(e, childParent);
		wld.name(e, "ids_options");

		const auto archIds = wld.fetch(e).pArchetype->ids_view();
		cnt::darray<ecs::Entity> ids;

		collect_ids(wld, e, ids, ecs::EntityIdOptions{}.archetype());
		expect_unique_direct_ids(wld, e, ids);
		CHECK(ids.size() == archIds.size());
		GAIA_FOR((uint32_t)archIds.size()) {
			CHECK(ids[i] == archIds[i]);
		}
		CHECK_FALSE(contains_id(ids, emptyTag));
		CHECK_FALSE(contains_id(ids, payload));
		CHECK_FALSE(contains_id(ids, (ecs::Entity)ecs::Pair(ecs::Parent, parent)));

		collect_ids(wld, e, ids, ecs::EntityIdOptions{}.dont_fragment());
		expect_unique_direct_ids(wld, e, ids);
		CHECK(ids.size() == 2);
		CHECK(contains_id(ids, emptyTag));
		CHECK(contains_id(ids, payload));

		collect_ids(wld, e, ids, ecs::EntityIdOptions{}.relation());
		expect_unique_direct_ids(wld, e, ids);
		CHECK(ids.size() == 1);
		CHECK(contains_id(ids, (ecs::Entity)ecs::Pair(ecs::Parent, parent)));

		collect_ids(wld, e, ids, ecs::EntityIdOptions{}.pairs());
		expect_unique_direct_ids(wld, e, ids);
		CHECK(contains_id(ids, (ecs::Entity)fragmentingPair));
		CHECK(contains_id(ids, (ecs::Entity)ecs::Pair(ecs::ChildOf, childParent)));
		CHECK(contains_id(ids, (ecs::Entity)ecs::Pair(ecs::Parent, parent)));
		CHECK_FALSE(contains_id(ids, position));
		CHECK_FALSE(contains_id(ids, emptyTag));

		collect_ids(wld, e, ids, ecs::EntityIdOptions{}.components());
		expect_unique_direct_ids(wld, e, ids);
		CHECK(contains_id(ids, position));
		CHECK(contains_id(ids, sparse));
		CHECK(contains_id(ids, emptyTag));
		CHECK(contains_id(ids, payload));
		CHECK(contains_id(ids, ecs::GAIA_ID(EntityDesc)));
		CHECK_FALSE(contains_id(ids, (ecs::Entity)fragmentingPair));
		CHECK_FALSE(contains_id(ids, (ecs::Entity)ecs::Pair(ecs::Parent, parent)));
		CHECK_FALSE(contains_id(ids, (ecs::Entity)ecs::Pair(ecs::ChildOf, childParent)));

		collect_ids(wld, e, ids, ecs::EntityIdOptions{}.dont_fragment().relation());
		expect_unique_direct_ids(wld, e, ids);
		CHECK(ids.size() == 3);
		CHECK(contains_id(ids, emptyTag));
		CHECK(contains_id(ids, payload));
		CHECK(contains_id(ids, (ecs::Entity)ecs::Pair(ecs::Parent, parent)));

		cnt::darray<ecs::Entity> defaultIds;
		collect_ids(wld, e, defaultIds);
		collect_ids(wld, e, ids, ecs::EntityIdOptions{}.components().pairs());
		CHECK(ids.size() == defaultIds.size());
		GAIA_FOR((uint32_t)ids.size()) {
			CHECK(ids[i] == defaultIds[i]);
		}
	}

	SUBCASE("in() includes inherited ids") {
		wld.add(position, ecs::Pair(ecs::OnInstantiate, ecs::Inherit));
		const auto prefab = wld.prefab();
		wld.add<Position>(prefab, {9.0f, 0.0f, 0.0f});
		const auto instance = wld.instantiate(prefab);

		CHECK(wld.has<Position>(instance));
		CHECK_FALSE(wld.has_direct(instance, position));

		cnt::darray<ecs::Entity> ids;
		collect_ids(wld, instance, ids);
		expect_unique_direct_ids(wld, instance, ids);
		CHECK_FALSE(contains_id(ids, position));
		CHECK(contains_id(ids, (ecs::Entity)ecs::Pair(ecs::Is, prefab)));

		collect_ids(wld, instance, ids, ecs::EntityIdOptions{}.components().pairs().in());
		expect_unique_ids(ids);
		CHECK(contains_id(ids, position));
		CHECK(contains_id(ids, (ecs::Entity)ecs::Pair(ecs::Is, prefab)));
		CHECK(wld.has(instance, position));
		CHECK_FALSE(wld.has_direct(instance, position));
	}
}

TEST_CASE("Component storage alignment matches alignof") {
	// Natural alignment is kept as-is, small types are not padded to pointer size.
	static_assert(mem::auto_view_policy<OverAlignedByte>::Alignment == 1);
	static_assert(mem::auto_view_policy<uint16_t>::Alignment == alignof(uint16_t));
	static_assert(mem::auto_view_policy<OverAligned16>::Alignment == 16);
	static_assert(mem::auto_view_policy<OverAligned64>::Alignment == 64);
	static_assert(mem::auto_view_policy<OverAlignedTag>::Alignment == 0);

	TestWorld twld;
	CHECK(wld.add<OverAligned16>().comp.alig() == 16);
	CHECK(wld.add<OverAligned64>().comp.alig() == 64);
}

TEST_CASE("Over-aligned table components stay aligned across archetype moves") {
	TestWorld twld;

	// Each add moves the entity to a new archetype. The 1-byte column ahead of
	// the over-aligned ones forces padding in every layout.
	constexpr uint32_t N = 100;
	cnt::darray<ecs::Entity> entities;
	GAIA_FOR(N) {
		const auto e = wld.add();
		wld.add<OverAlignedByte>(e, {(uint8_t)i});
		wld.add<OverAligned16>(e, {(float)i, 2.0f, 3.0f, 4.0f});
		wld.add<OverAligned64>(e, {i});
		wld.add<OverAlignedTag>(e);
		entities.push_back(e);
	}

	GAIA_FOR(N) {
		const auto e = entities[i];
		const auto& v16 = wld.get<OverAligned16>(e);
		const auto& v64 = wld.get<OverAligned64>(e);
		CHECK(is_aligned_to(&v16, alignof(OverAligned16)));
		CHECK(is_aligned_to(&v64, alignof(OverAligned64)));
		CHECK(v16.x == doctest::Approx((float)i));
		CHECK(v16.w == doctest::Approx(4.0f));
		CHECK(v64.value == i);
		CHECK(wld.get<OverAlignedByte>(e).value == (uint8_t)i);
	}

	// Moving back out of the over-aligned archetypes keeps the remaining data intact.
	GAIA_FOR(N) {
		const auto e = entities[i];
		wld.del<OverAlignedByte>(e);
		const auto& v64 = wld.get<OverAligned64>(e);
		CHECK(is_aligned_to(&v64, alignof(OverAligned64)));
		CHECK(v64.value == i);
	}
}

TEST_CASE("Over-aligned sparse component is aligned") {
	TestWorld twld;

	cnt::darray<ecs::Entity> entities;
	GAIA_FOR(100) {
		const auto e = wld.add();
		wld.add<OverAlignedByte>(e, {(uint8_t)i});
		wld.add<OverAlignedSparse>(e, {i});
		entities.push_back(e);
	}

	GAIA_FOR(100) {
		const auto& value = wld.get<OverAlignedSparse>(entities[i]);
		CHECK(is_aligned_to(&value, alignof(OverAlignedSparse)));
		CHECK(value.value == i);
	}
}

TEST_CASE("Over-aligned runtime table component stays aligned across archetype moves") {
	TestWorld twld;

	constexpr uint32_t Alig = 32;
	const auto& item = add_runtime_component(wld, "Runtime_OverAligned32", Alig, ecs::DataStorageType::Table, Alig);
	CHECK(item.comp.alig() == Alig);

	cnt::darray<ecs::Entity> entities;
	GAIA_FOR(100) {
		const auto e = wld.add();
		wld.add<OverAlignedByte>(e, {(uint8_t)i});
		uint8_t payload[Alig]{};
		payload[0] = (uint8_t)i;
		CHECK(wld.add_raw(e, item.entity, payload, Alig));
		entities.push_back(e);
	}

	GAIA_FOR(100) {
		const auto view = wld.get_raw(entities[i], item.entity);
		CHECK(view.valid());
		if (!view.valid())
			continue;
		CHECK(is_aligned_to(view.data, Alig));
		CHECK(((const uint8_t*)view.data)[0] == (uint8_t)i);
	}
}

struct RegFragSparseComp {
	GAIA_STORAGE(Sparse);
	int v = 77;
};
struct RegDontFragSparseComp {
	GAIA_STORAGE(DontFragment);
	int v = 88;
};

TEST_CASE("EntityBuilder allocates fragmenting sparse payloads") {
	TestWorld twld;
	uint32_t fragHits = 0;
	wld.observer().event(ecs::ObserverEvent::OnAdd).all<RegFragSparseComp>().on_each([&](ecs::Iter&) {
		++fragHits;
	});

	const auto e = wld.add();
	wld.build(e).add<RegFragSparseComp>().commit();
	CHECK(wld.has<RegFragSparseComp>(e));
	CHECK(wld.get<RegFragSparseComp>(e).v == 77);
	CHECK(fragHits == 1);
}

TEST_CASE("Sparse duplicate add ignores existing payload") {
	TestWorld twld;
	uint32_t fragHits = 0;
	uint32_t dfHits = 0;
	wld.observer().event(ecs::ObserverEvent::OnAdd).all<RegFragSparseComp>().on_each([&](ecs::Iter&) {
		++fragHits;
	});
	wld.observer().event(ecs::ObserverEvent::OnAdd).all<RegDontFragSparseComp>().on_each([&](ecs::Iter&) {
		++dfHits;
	});

	const auto e = wld.add();
	wld.add<RegFragSparseComp>(e, {123});
	wld.add<RegFragSparseComp>(e, {999});
	CHECK(wld.get<RegFragSparseComp>(e).v == 123);
	CHECK(fragHits == 1);

	wld.add<RegDontFragSparseComp>(e, {55});
	CHECK(wld.get<RegDontFragSparseComp>(e).v == 55);
	CHECK(dfHits == 1);
	wld.add<RegDontFragSparseComp>(e, {66});
	CHECK(wld.get<RegDontFragSparseComp>(e).v == 55);
	CHECK(dfHits == 1);
}

TEST_CASE("Runtime DontFragment component registration") {
	TestWorld twld;
	const auto& dfItem = add_runtime_component(wld, "Runtime_DontFrag_U32", sizeof(uint32_t), ecs::DataStorageType::DontFragment, alignof(uint32_t));
	CHECK(wld.has(dfItem.entity, ecs::DontFragment));
	CHECK(dfItem.comp.storage_type() == ecs::DataStorageType::Sparse);

	const auto e1 = wld.add();
	const auto e2 = wld.add();
	const uint32_t val = 0xCAFEBABEU;
	CHECK(wld.add_raw(e1, dfItem.entity, &val, sizeof(val)));
	CHECK(wld.fetch(e1).pArchetype == wld.fetch(e2).pArchetype);
	const auto raw = wld.get_raw(e1, dfItem.entity);
	CHECK(raw.valid());
	CHECK(*static_cast<const uint32_t*>(raw.data) == val);
}

TEST_CASE("Runtime SoA default save and load") {
	TestWorld twld;
	const uint16_t soaSizes[2] = {sizeof(float), sizeof(float)};
	ecs::ComponentDesc soaDesc{};
	soaDesc.name = util::str_view("Runtime_SoA_Vec2");
	soaDesc.size = sizeof(float) * 2;
	soaDesc.alig = alignof(float);
	soaDesc.soa = 2;
	soaDesc.pSoaSizes = soaSizes;
	const auto& soaItem = wld.add(soaDesc);
	CHECK(soaItem.func_save == nullptr);
	CHECK(soaItem.func_load == nullptr);

	// Allocate two SoA buffers with capacity 4, fill row 1, save row 1, load into dst row 2
	alignas(16) uint8_t srcBuf[64]{};
	alignas(16) uint8_t dstBuf[64]{};
	const std::span<const uint16_t> fieldSpan{soaSizes, 2};
	const float sx = 3.5f;
	const float sy = -7.25f;
	memcpy(mem::data_view_policy_soa_erased::set(srcBuf, alignof(float), fieldSpan, 0, 1, 4), &sx, sizeof(float));
	memcpy(mem::data_view_policy_soa_erased::set(srcBuf, alignof(float), fieldSpan, 1, 1, 4), &sy, sizeof(float));

	ser::bin_stream stream;
	auto serRt = ser::make_serializer(stream);
	soaItem.save(serRt, srcBuf, 1, 2, 4);
	CHECK_FALSE(serRt.failed());
	serRt.seek(0);
	soaItem.load(serRt, dstBuf, 2, 3, 4);
	CHECK_FALSE(serRt.failed());

	float dx = 0.0f;
	float dy = 0.0f;
	memcpy(&dx, mem::data_view_policy_soa_erased::get(dstBuf, alignof(float), fieldSpan, 0, 2, 4), sizeof(float));
	memcpy(&dy, mem::data_view_policy_soa_erased::get(dstBuf, alignof(float), fieldSpan, 1, 2, 4), sizeof(float));
	CHECK(dx == 3.5f);
	CHECK(dy == -7.25f);
}

TEST_CASE("DontFragment component detached when component entity is deleted") {
	TestWorld twld;
	const auto& dfItem = add_runtime_component(
			wld, "Runtime_DontFrag_DeleteTest", sizeof(uint32_t), ecs::DataStorageType::DontFragment, alignof(uint32_t));
	const auto e1 = wld.add();
	const auto e2 = wld.add();
	const uint32_t v = 77U;
	CHECK(wld.add_raw(e1, dfItem.entity, &v, sizeof(v)));
	CHECK(wld.add_raw(e2, dfItem.entity, &v, sizeof(v)));
	CHECK(wld.has(e1, dfItem.entity));
	CHECK(wld.has(e2, dfItem.entity));

	wld.del(dfItem.entity);
	CHECK_FALSE(wld.has(e1, dfItem.entity));
	CHECK_FALSE(wld.has(e2, dfItem.entity));
}

TEST_CASE("ComponentCacheItem::cmp rejects raw memcmp for runtime SoA") {
	TestWorld twld;
	const uint16_t soaSizes[2] = {sizeof(float), sizeof(float)};
	ecs::ComponentDesc soaDesc{};
	soaDesc.name = util::str_view("Runtime_SoA_CmpTest");
	soaDesc.size = sizeof(float) * 2;
	soaDesc.alig = alignof(float);
	soaDesc.soa = 2;
	soaDesc.pSoaSizes = soaSizes;
	const auto& soaItem = wld.add(soaDesc);
	CHECK(soaItem.func_cmp == nullptr);
#if !GAIA_ASSERT_ENABLED
	alignas(16) uint8_t bufA[32]{};
	alignas(16) uint8_t bufB[32]{};
	CHECK_FALSE(soaItem.cmp(bufA, bufB));
#endif
}

TEST_CASE("Runtime SoA preserves field values across move, swap, and binary save/load") {
	TestWorld twld;
	const uint16_t soaSizes[4] = {sizeof(uint32_t), sizeof(uint16_t), sizeof(uint8_t), sizeof(double)};
	ecs::ComponentDesc desc{};
	desc.name = util::str_view("Runtime_SoA_LinearOps");
	desc.size = sizeof(uint32_t) + sizeof(uint16_t) + sizeof(uint8_t) + sizeof(double);
	desc.alig = 16;
	desc.soa = 4;
	desc.pSoaSizes = soaSizes;
	const auto& item = wld.add(desc);

	const uint32_t cap = 4;
	const uint32_t bytes = item.calc_new_mem_offset(0, cap);
	CHECK(bytes % item.comp.alig() == 0U);
	cnt::darray<uint8_t> bufA(bytes + 16U);
	cnt::darray<uint8_t> bufB(bytes + 16U);
	memset(bufA.data(), 0, bufA.size());
	memset(bufB.data(), 0, bufB.size());
	auto* pA = (uint8_t*)mem::align<16>((uintptr_t)bufA.data());
	auto* pB = (uint8_t*)mem::align<16>((uintptr_t)bufB.data());
	const std::span<const uint16_t> fieldSpan{soaSizes, 4};

	auto writeRow = [&](uint8_t* base, uint32_t row, uint32_t a, uint16_t b, uint8_t c, double d) {
		memcpy(mem::data_view_policy_soa_erased::set(base, 16, fieldSpan, 0, row, cap), &a, sizeof(a));
		memcpy(mem::data_view_policy_soa_erased::set(base, 16, fieldSpan, 1, row, cap), &b, sizeof(b));
		memcpy(mem::data_view_policy_soa_erased::set(base, 16, fieldSpan, 2, row, cap), &c, sizeof(c));
		memcpy(mem::data_view_policy_soa_erased::set(base, 16, fieldSpan, 3, row, cap), &d, sizeof(d));
	};
	auto checkRow = [&](const uint8_t* base, uint32_t row, uint32_t ea, uint16_t eb, uint8_t ec, double ed) {
		uint32_t a = 0;
		uint16_t b = 0;
		uint8_t c = 0;
		double d = 0.0;
		memcpy(&a, mem::data_view_policy_soa_erased::get(base, 16, fieldSpan, 0, row, cap), sizeof(a));
		memcpy(&b, mem::data_view_policy_soa_erased::get(base, 16, fieldSpan, 1, row, cap), sizeof(b));
		memcpy(&c, mem::data_view_policy_soa_erased::get(base, 16, fieldSpan, 2, row, cap), sizeof(c));
		memcpy(&d, mem::data_view_policy_soa_erased::get(base, 16, fieldSpan, 3, row, cap), sizeof(d));
		CHECK(a == ea);
		CHECK(b == eb);
		CHECK(c == ec);
		CHECK(d == ed);
	};

	writeRow(pA, 0, 101U, 202U, 7U, 3.25);
	writeRow(pA, 1, 303U, 404U, 9U, -6.5);

	// Test O(K) move & swap via copy/move/swap
	item.copy(pB, pA, 2, 0, cap, cap);
	item.move(pB, pA, 3, 1, cap, cap);
	checkRow(pB, 2, 101U, 202U, 7U, 3.25);
	checkRow(pB, 3, 303U, 404U, 9U, -6.5);

	item.swap(pB, pB, 2, 3, cap, cap);
	checkRow(pB, 2, 303U, 404U, 9U, -6.5);
	checkRow(pB, 3, 101U, 202U, 7U, 3.25);

	// Test O(K + N*K) save/load round-trip
	ser::bin_stream s;
	auto serObj = ser::make_serializer(s);
	item.save(serObj, pB, 2, 4, cap);
	serObj.seek(0);
	memset(pA, 0, bytes);
	item.load(serObj, pA, 0, 2, cap);
	checkRow(pA, 0, 303U, 404U, 9U, -6.5);
	checkRow(pA, 1, 101U, 202U, 7U, 3.25);
}
namespace {
struct WideSoA16 {
	GAIA_LAYOUT(SoA);
	float m0;
	uint8_t m1;
	uint16_t m2;
	double m3;
	uint32_t m4;
	int64_t m5;
	int8_t m6;
	uint64_t m7;
	float m8;
	uint8_t m9;
	uint16_t m10;
	double m11;
	uint32_t m12;
	int64_t m13;
	int8_t m14;
	uint64_t m15;
};
struct WideSoA31 {
	GAIA_LAYOUT(SoA);
	float m0;
	uint8_t m1;
	uint16_t m2;
	double m3;
	uint32_t m4;
	int64_t m5;
	int8_t m6;
	uint64_t m7;
	float m8;
	uint8_t m9;
	uint16_t m10;
	double m11;
	uint32_t m12;
	int64_t m13;
	int8_t m14;
	uint64_t m15;
	float m16;
	uint8_t m17;
	uint16_t m18;
	double m19;
	uint32_t m20;
	int64_t m21;
	int8_t m22;
	uint64_t m23;
	float m24;
	uint8_t m25;
	uint16_t m26;
	double m27;
	uint32_t m28;
	int64_t m29;
	int8_t m30;
};

	template <typename S>
	S wide_soa_row(uint32_t seed) {
		S row{};
		meta::each_member(row, [&](auto&... members) {
			uint32_t k = 0;
			((members = (core::raw_t<decltype(members)>)(seed * 3 + (k++) + 1)), ...);
		});
		return row;
	}

	template <typename S>
	bool wide_soa_equal(const S& left, const S& right) {
		return meta::struct_to_tuple(left) == meta::struct_to_tuple(right);
	}

	template <typename S, uint32_t Members>
	void wide_soa_roundtrip() {
		static_assert(std::tuple_size_v<decltype(meta::struct_to_tuple(std::declval<S>()))> == Members);
		CHECK(meta::struct_member_count<S>() == Members);

		TestWorld twld;

		const auto& item = wld.add<S>();
		CHECK(item.comp.soa() == Members);

		constexpr uint32_t N = 100;
		cnt::darray<ecs::Entity> entities;
		GAIA_FOR(N) {
			const auto e = wld.add();
			wld.add<S>(e, wide_soa_row<S>(i));
			entities.push_back(e);
		}

		// Read back whole rows by entity.
		GAIA_FOR(N) {
			CHECK(wide_soa_equal(wld.get<S>(entities[i]), wide_soa_row<S>(i)));
		}

		// Iterate through the SoA views: verify the first and last member columns and whole rows.
		auto q = wld.query().template all<S>();
		uint32_t seen = 0;
		q.each([&](ecs::Iter& it) {
			auto view = it.template view<S>();
			auto first = view.template get<0>();
			auto last = view.template get<Members - 1>();
			GAIA_EACH(it) {
				const auto row = (S)view[i];
				const auto seed = (uint32_t)(((uint32_t)first[i]) - 1) / 3;
				CHECK(wide_soa_equal(row, wide_soa_row<S>(seed)));
				CHECK(last[i] == std::get<Members - 1>(meta::struct_to_tuple(wide_soa_row<S>(seed))));
				++seen;
			}
		});
		CHECK(seen == N);

		// Write through the mutable SoA views: one column, then a whole row.
		auto qMut = wld.query().template all<S&>();
		qMut.each([&](ecs::Iter& it) {
			auto view = it.template view_mut<S>();
			auto last = view.template set<Members - 1>();
			GAIA_EACH(it) {
				last[i] = (core::raw_t<decltype(last[i])>)100;
			}
			auto first = view.template get<0>();
			GAIA_EACH(it) {
				if (((uint32_t)first[i] - 1) / 3 == 7)
					view[i] = wide_soa_row<S>(1000);
			}
		});

		uint32_t sevens = 0;
		GAIA_FOR(N) {
			const auto expected = i == 7 ? wide_soa_row<S>(1000) : wide_soa_row<S>(i);
			const auto actual = wld.get<S>(entities[i]);
			if (i == 7) {
				CHECK(wide_soa_equal(actual, expected));
				++sevens;
			} else {
				// Every member except the last still matches; the last was overwritten with 100.
				const auto a = meta::struct_to_tuple(actual);
				const auto e = meta::struct_to_tuple(expected);
				CHECK(std::get<0>(a) == std::get<0>(e));
				CHECK(std::get<Members / 2>(a) == std::get<Members / 2>(e));
				CHECK(std::get<Members - 2>(a) == std::get<Members - 2>(e));
				CHECK((double)std::get<Members - 1>(a) == 100.0);
			}
		}
		CHECK(sevens == 1);
	}
} // namespace

TEST_CASE("SoA component reflects 16 members") {
	wide_soa_roundtrip<WideSoA16, 16>();
}

TEST_CASE("SoA component reflects 31 members") {
	wide_soa_roundtrip<WideSoA31, 31>();
}
namespace {
template <uint32_t N>
struct SoABlob {
	char bytes[N];
};
static_assert(sizeof(SoABlob<256>) == 256);

template <uint32_t N>
SoABlob<N> soa_blob(uint32_t seed) {
	SoABlob<N> b{};
	GAIA_FOR(N) b.bytes[i] = (char)((seed * 31 + i * 7) & 0x7F);
	return b;
}

template <uint32_t N>
bool soa_blob_equal(const SoABlob<N>& l, const SoABlob<N>& r) {
	return memcmp(l.bytes, r.bytes, N) == 0;
}

struct LargeMemberSoA256 {
	GAIA_LAYOUT(SoA);
	uint32_t id;
	SoABlob<256> text;
	uint16_t len;
};
struct LargeMemberSoA4096 {
	GAIA_LAYOUT(SoA);
	uint32_t id;
	SoABlob<4096> text;
	uint16_t len;
};
struct LargeMemberSoA20000 {
	GAIA_LAYOUT(SoA);
	uint32_t id;
	SoABlob<20000> text;
	uint16_t len;
};
struct LargeMemberSoA60000 {
	GAIA_LAYOUT(SoA);
	uint32_t id;
	SoABlob<60000> text;
	uint16_t len;
};
//! 31 members mixing large (256, 300, 1024, 4096 B) and small members.
struct LargeMixedSoA31 {
	GAIA_LAYOUT(SoA);
	uint32_t m0;
	SoABlob<256> m1;
	uint8_t m2;
	SoABlob<300> m3;
	uint16_t m4;
	double m5;
	SoABlob<1024> m6;
	uint8_t m7;
	uint32_t m8;
	SoABlob<4096> m9;
	float m10;
	uint16_t m11;
	SoABlob<256> m12;
	uint64_t m13;
	uint8_t m14;
	SoABlob<300> m15;
	uint32_t m16;
	uint16_t m17;
	double m18;
	SoABlob<1024> m19;
	uint8_t m20;
	float m21;
	uint64_t m22;
	SoABlob<256> m23;
	uint8_t m24;
	uint16_t m25;
	uint32_t m26;
	double m27;
	uint8_t m28;
	SoABlob<300> m29;
	uint32_t m30;
};

template <typename S, uint32_t N, uint32_t Rows>
void large_member_roundtrip() {
	static_assert(sizeof(S::text) == N);
	TestWorld twld;
	const auto& item = wld.add<S>();
	CHECK(item.comp.soa() == 3);
	CHECK(item.soaSizes[1] == N);
	CHECK(item.comp.size() == sizeof(S));

	cnt::darray<ecs::Entity> entities;
	GAIA_FOR(Rows) {
		const auto e = wld.add();
		S row{};
		row.id = i;
		row.text = soa_blob<N>(i);
		row.len = (uint16_t)(i + 1);
		wld.add<S>(e, row);
		entities.push_back(e);
	}

	GAIA_FOR(Rows) {
		const auto row = wld.get<S>(entities[i]);
		CHECK(row.id == i);
		CHECK(soa_blob_equal(row.text, soa_blob<N>(i)));
		CHECK(row.len == i + 1);
	}

	// Read through view.
	uint32_t seen = 0;
	wld.query().template all<S>().each([&](ecs::Iter& it) {
		auto view = it.template view<S>();
		auto ids = view.template get<0>();
		auto text = view.template get<1>();
		auto len = view.template get<2>();
		GAIA_EACH(it) {
			const auto seed = (uint32_t)ids[i];
			CHECK(soa_blob_equal(text[i], soa_blob<N>(seed)));
			CHECK(len[i] == seed + 1);
			++seen;
		}
	});
	CHECK(seen == Rows);

	// Write through view_mut: the large column and a whole row.
	wld.query().template all<S&>().each([&](ecs::Iter& it) {
		auto view = it.template view_mut<S>();
		auto ids = view.template get<0>();
		auto text = view.template set<1>();
		GAIA_EACH(it) {
			text[i] = soa_blob<N>((uint32_t)ids[i] + 500);
		}
	});
	GAIA_FOR(Rows) {
		const auto row = wld.get<S>(entities[i]);
		CHECK(row.id == i);
		CHECK(soa_blob_equal(row.text, soa_blob<N>(i + 500)));
		CHECK(row.len == i + 1);
	}
}
} // namespace

TEST_CASE("SoA component with a 256 byte member") {
	large_member_roundtrip<LargeMemberSoA256, 256, 200>();
}

TEST_CASE("SoA component with a 4096 byte member") {
	large_member_roundtrip<LargeMemberSoA4096, 4096, 50>();
}

TEST_CASE("SoA component with a 20000 byte member") {
	large_member_roundtrip<LargeMemberSoA20000, 20000, 5>();
}

TEST_CASE("SoA component with a 60000 byte member") {
	large_member_roundtrip<LargeMemberSoA60000, 60000, 3>();
}

TEST_CASE("SoA component with 31 mixed large and small members") {
	using S = LargeMixedSoA31;
	static_assert(std::tuple_size_v<decltype(meta::struct_to_tuple(std::declval<S>()))> == 31);
	TestWorld twld;
	const auto& item = wld.add<S>();
	CHECK(item.comp.soa() == 31);
	CHECK(item.soaSizes[9] == 4096);
	CHECK(item.soaSizes[1] == 256);
	CHECK(item.soaSizes[2] == 1);

	constexpr uint32_t N = 40;
	auto make = [](uint32_t seed) {
		S r{};
		r.m0 = seed;
		r.m1 = soa_blob<256>(seed);
		r.m2 = (uint8_t)(seed + 2);
		r.m3 = soa_blob<300>(seed + 3);
		r.m4 = (uint16_t)(seed + 4);
		r.m5 = seed + 5.0;
		r.m6 = soa_blob<1024>(seed + 6);
		r.m9 = soa_blob<4096>(seed + 9);
		r.m10 = (float)seed + 10.0f;
		r.m12 = soa_blob<256>(seed + 12);
		r.m13 = seed + 13ULL;
		r.m15 = soa_blob<300>(seed + 15);
		r.m19 = soa_blob<1024>(seed + 19);
		r.m23 = soa_blob<256>(seed + 23);
		r.m29 = soa_blob<300>(seed + 29);
		r.m30 = seed + 30;
		return r;
	};
	auto equal = [](const S& a, const S& b) {
		return a.m0 == b.m0 && soa_blob_equal(a.m1, b.m1) && a.m2 == b.m2 && soa_blob_equal(a.m3, b.m3) && a.m4 == b.m4 &&
					 a.m5 == b.m5 && soa_blob_equal(a.m6, b.m6) && soa_blob_equal(a.m9, b.m9) && a.m10 == b.m10 &&
					 soa_blob_equal(a.m12, b.m12) && a.m13 == b.m13 && soa_blob_equal(a.m15, b.m15) &&
					 soa_blob_equal(a.m19, b.m19) && soa_blob_equal(a.m23, b.m23) && soa_blob_equal(a.m29, b.m29) &&
					 a.m30 == b.m30;
	};

	cnt::darray<ecs::Entity> entities;
	GAIA_FOR(N) {
		const auto e = wld.add();
		wld.add<S>(e, make(i));
		entities.push_back(e);
	}
	GAIA_FOR(N) {
		CHECK(equal(wld.get<S>(entities[i]), make(i)));
	}

	uint32_t seen = 0;
	wld.query().all<S>().each([&](ecs::Iter& it) {
		auto view = it.view<S>();
		auto m0 = view.get<0>();
		auto m9 = view.get<9>();
		auto m30 = view.get<30>();
		GAIA_EACH(it) {
			const auto seed = (uint32_t)m0[i];
			CHECK(soa_blob_equal(m9[i], soa_blob<4096>(seed + 9)));
			CHECK(m30[i] == seed + 30);
			CHECK(equal((S)view[i], make(seed)));
			++seen;
		}
	});
	CHECK(seen == N);

	wld.query().all<S&>().each([&](ecs::Iter& it) {
		auto view = it.view_mut<S>();
		auto m0 = view.get<0>();
		auto m9 = view.set<9>();
		auto m2 = view.set<2>();
		GAIA_EACH(it) {
			m9[i] = soa_blob<4096>((uint32_t)m0[i] + 900);
			m2[i] = 77;
		}
	});
	GAIA_FOR(N) {
		const auto row = wld.get<S>(entities[i]);
		CHECK(soa_blob_equal(row.m9, soa_blob<4096>(i + 900)));
		CHECK(row.m2 == 77);
		CHECK(soa_blob_equal(row.m1, soa_blob<256>(i)));
		CHECK(row.m30 == i + 30);
	}
}

TEST_CASE("Component storage alignment matches alignof") {
	// Natural alignment is kept as-is, small types are not padded to pointer size.
	static_assert(mem::auto_view_policy<OverAlignedByte>::Alignment == 1);
	static_assert(mem::auto_view_policy<uint16_t>::Alignment == alignof(uint16_t));
	static_assert(mem::auto_view_policy<OverAligned16>::Alignment == 16);
	static_assert(mem::auto_view_policy<OverAligned64>::Alignment == 64);
	static_assert(mem::auto_view_policy<OverAlignedTag>::Alignment == 0);

	TestWorld twld;
	CHECK(wld.add<OverAligned16>().comp.alig() == 16);
	CHECK(wld.add<OverAligned64>().comp.alig() == 64);
}

TEST_CASE("Over-aligned table components stay aligned across archetype moves") {
	TestWorld twld;

	// Each add moves the entity to a new archetype. The 1-byte column ahead of
	// the over-aligned ones forces padding in every layout.
	constexpr uint32_t N = 100;
	cnt::darray<ecs::Entity> entities;
	GAIA_FOR(N) {
		const auto e = wld.add();
		wld.add<OverAlignedByte>(e, {(uint8_t)i});
		wld.add<OverAligned16>(e, {(float)i, 2.0f, 3.0f, 4.0f});
		wld.add<OverAligned64>(e, {i});
		wld.add<OverAlignedTag>(e);
		entities.push_back(e);
	}

	GAIA_FOR(N) {
		const auto e = entities[i];
		const auto& v16 = wld.get<OverAligned16>(e);
		const auto& v64 = wld.get<OverAligned64>(e);
		CHECK(is_aligned_to(&v16, alignof(OverAligned16)));
		CHECK(is_aligned_to(&v64, alignof(OverAligned64)));
		CHECK(v16.x == doctest::Approx((float)i));
		CHECK(v16.w == doctest::Approx(4.0f));
		CHECK(v64.value == i);
		CHECK(wld.get<OverAlignedByte>(e).value == (uint8_t)i);
	}

	// Moving back out of the over-aligned archetypes keeps the remaining data intact.
	GAIA_FOR(N) {
		const auto e = entities[i];
		wld.del<OverAlignedByte>(e);
		const auto& v64 = wld.get<OverAligned64>(e);
		CHECK(is_aligned_to(&v64, alignof(OverAligned64)));
		CHECK(v64.value == i);
	}
}

TEST_CASE("Over-aligned sparse component is aligned") {
	TestWorld twld;

	cnt::darray<ecs::Entity> entities;
	GAIA_FOR(100) {
		const auto e = wld.add();
		wld.add<OverAlignedByte>(e, {(uint8_t)i});
		wld.add<OverAlignedSparse>(e, {i});
		entities.push_back(e);
	}

	GAIA_FOR(100) {
		const auto& value = wld.get<OverAlignedSparse>(entities[i]);
		CHECK(is_aligned_to(&value, alignof(OverAlignedSparse)));
		CHECK(value.value == i);
	}
}

TEST_CASE("Over-aligned runtime table component stays aligned across archetype moves") {
	TestWorld twld;

	constexpr uint32_t Alig = 32;
	const auto& item = add_runtime_component(wld, "Runtime_OverAligned32", Alig, ecs::DataStorageType::Table, Alig);
	CHECK(item.comp.alig() == Alig);

	cnt::darray<ecs::Entity> entities;
	GAIA_FOR(100) {
		const auto e = wld.add();
		wld.add<OverAlignedByte>(e, {(uint8_t)i});
		uint8_t payload[Alig]{};
		payload[0] = (uint8_t)i;
		CHECK(wld.add_raw(e, item.entity, payload, Alig));
		entities.push_back(e);
	}

	GAIA_FOR(100) {
		const auto view = wld.get_raw(entities[i], item.entity);
		CHECK(view.valid());
		if (!view.valid())
			continue;
		CHECK(is_aligned_to(view.data, Alig));
		CHECK(((const uint8_t*)view.data)[0] == (uint8_t)i);
	}
}

TEST_CASE("Storage - erased SoA moves and swaps account for padding and capacity") {
	ecs::World world;
	constexpr uint32_t Fields = 31;
	uint16_t sizes[Fields]{};
	uint32_t payloadSize = 0;
	GAIA_FOR(Fields) {
		sizes[i] = (uint16_t)(1 + i % 8);
		payloadSize += sizes[i];
	}

	ecs::ComponentDesc desc;
	desc.name = "ErasedSoA31";
	desc.size = payloadSize;
	desc.alig = 8;
	desc.soa = Fields;
	desc.pSoaSizes = sizes;
	const auto& item = world.add(desc);

	alignas(64) uint8_t first[2048]{};
	alignas(64) uint8_t second[2048]{};
	constexpr uint32_t FirstCapacity = 4;
	constexpr uint32_t SecondCapacity = 9;
	const std::span<const uint16_t> columns(sizes, Fields);
	using View = mem::data_view_policy_soa_erased;

	GAIA_FOR(Fields) {
		std::memset(View::set(first, desc.alig, columns, i, 1, FirstCapacity), (int)i + 1, sizes[i]);
		std::memset(View::set(second, desc.alig, columns, i, 5, SecondCapacity), (int)i + 64, sizes[i]);
	}

	item.move(second, first, 3, 1, SecondCapacity, FirstCapacity);
	item.swap(first, second, 1, 5, FirstCapacity, SecondCapacity);

	GAIA_FOR(Fields) {
		const auto* copied = View::get(second, desc.alig, columns, i, 3, SecondCapacity);
		const auto* swappedFirst = View::get(first, desc.alig, columns, i, 1, FirstCapacity);
		const auto* swappedSecond = View::get(second, desc.alig, columns, i, 5, SecondCapacity);
		GAIA_FOR_(sizes[i], j) {
			CHECK(copied[j] == i + 1);
			CHECK(swappedFirst[j] == i + 64);
			CHECK(swappedSecond[j] == i + 1);
		}
	}
}
namespace {
	struct AlignedSoA {
		GAIA_LAYOUT(SoA16);
		OverAligned64 value;
	};
} // namespace

TEST_CASE("Storage - SoA16 supports members aligned to 64 bytes") {
	TestWorld twld;
	const auto entity = wld.add();
	wld.add<AlignedSoA>(entity, {{42}});

	const auto values = wld.get_chunk(entity)->view<AlignedSoA>().get<0>();
	CHECK(is_aligned_to(values.data(), alignof(OverAligned64)));
	CHECK(values[0].value == 42);
}

#if !GAIA_ECS_CHUNK_ALLOCATOR && UINTPTR_MAX == UINT64_MAX
TEST_CASE("Storage - heap chunks fit two rows at the legacy capacity boundary") {
	TestWorld twld;
	ecs::ComponentDesc desc;
	desc.name = "HeapChunkRow";
	desc.size = 32511;
	desc.alig = 1;
	const auto component = wld.add(desc).entity;

	const auto first = wld.add();
	const auto second = wld.add();
	wld.add(first, component);
	wld.add(second, component);
	CHECK(wld.get_chunk(first)->capacity() == 2);
	CHECK(wld.get_chunk(first) == wld.get_chunk(second));
}
#endif
