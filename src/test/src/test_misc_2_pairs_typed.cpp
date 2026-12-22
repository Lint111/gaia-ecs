#include "test_common.h"

struct AutoRegQueryProbe {
	int value = 0;
};

struct AutoRegSystemProbe {
	int value = 0;
};

struct AutoRegObserverProbe {
	int value = 0;
};

struct ErasedPairRelationTag {};
struct ErasedPairTargetTag {};
struct ErasedPairPayload {
	float x;
	float y;
};

struct SparsePairConstructed {
	GAIA_STORAGE(Sparse);
	uint32_t value;

	SparsePairConstructed(): value(42) {}
};

struct AddNDontFragmentValue {
	GAIA_STORAGE(DontFragment);
	float x = 0.0f;
};

TEST_CASE("Erased pair access preserves compile-time target-owned payload metadata") {
	using PairType = ecs::pair<ErasedPairRelationTag, ErasedPairPayload>;

	TestWorld twld;
	const auto source = wld.add();
	wld.add<PairType>(source, {1.0f, 2.0f});

	const auto relation = wld.add<PairType::rel>().entity;
	const auto target = wld.add<PairType::tgt>().entity;
	const auto pair = (ecs::Entity)ecs::Pair(relation, target);
	CHECK(wld.comp_cache().find_pair_payload(pair)->entity == target);

	const auto initial = wld.get_raw(source, pair);
	CHECK(initial.valid());
	CHECK(initial.size == sizeof(ErasedPairPayload));
	if (initial.size != sizeof(ErasedPairPayload))
		return;
	CHECK(((const ErasedPairPayload*)initial.data)->x == doctest::Approx(1.0f));

	auto mutableView = wld.mut_raw(source, pair);
	CHECK(mutableView.valid());
	CHECK(mutableView.size == sizeof(ErasedPairPayload));
	if (mutableView.size != sizeof(ErasedPairPayload))
		return;
	((ErasedPairPayload*)mutableView.data)->y = 3.0f;
	wld.modify_raw(source, pair);
	CHECK(wld.get<PairType>(source).y == doctest::Approx(3.0f));

	const ErasedPairPayload replacement{4.0f, 5.0f};
	CHECK(wld.set_raw(source, pair, &replacement, sizeof(replacement)));
	CHECK(wld.get<PairType>(source).x == doctest::Approx(4.0f));
	CHECK(wld.get<PairType>(source).y == doctest::Approx(5.0f));

	uint32_t exactSetCalls = 0;
	const auto onExactSet = wld.observer()
															.event(ecs::ObserverEvent::OnSet)
															.all(pair)
															.on_each([&](ecs::Entity entity) {
																CHECK(entity == source);
																++exactSetCalls;
															})
															.entity();
	(void)onExactSet;
	uint32_t relationWildcardSetCalls = 0;
	const auto onRelationWildcardSet = wld.observer()
																				 .event(ecs::ObserverEvent::OnSet)
																				 .all(ecs::Pair(relation, ecs::All))
																				 .on_each([&](ecs::Entity entity) {
																					 CHECK(entity == source);
																					 ++relationWildcardSetCalls;
																				 })
																				 .entity();
	(void)onRelationWildcardSet;
	uint32_t targetWildcardSetCalls = 0;
	const auto onTargetWildcardSet = wld.observer()
																			 .event(ecs::ObserverEvent::OnSet)
																			 .all(ecs::Pair(ecs::All, target))
																			 .on_each([&](ecs::Entity entity) {
																				 CHECK(entity == source);
																				 ++targetWildcardSetCalls;
																			 })
																			 .entity();
	(void)onTargetWildcardSet;
	uint32_t anyPairSetCalls = 0;
	const auto onAnyPairSet = wld.observer()
																.event(ecs::ObserverEvent::OnSet)
																.all(ecs::Pair(ecs::All, ecs::All))
																.on_each([&](ecs::Entity entity) {
																	CHECK(entity == source);
																	++anyPairSetCalls;
																})
																.entity();
	(void)onAnyPairSet;
	wld.modify_raw(source, pair);
	CHECK(exactSetCalls == 1);
	CHECK(relationWildcardSetCalls == 1);
	CHECK(targetWildcardSetCalls == 1);
	CHECK(anyPairSetCalls == 1);

	auto cursor = wld.cursor(source, pair);
	CHECK(cursor.valid());
	CHECK(cursor.type() == pair);
	CHECK(cursor.size() == sizeof(ErasedPairPayload));
	CHECK(((const ErasedPairPayload*)cursor.ptr())->x == doctest::Approx(4.0f));

	auto query = wld.query().all(pair);
	CHECK(query.count() == 1);
	query.each([&](ecs::Iter& it) {
		const auto raw = it.view_raw(0);
		CHECK(raw.size() == it.size());
		if (raw.size() == 0)
			return;
		CHECK(((const ErasedPairPayload*)raw[0].data)->y == doctest::Approx(5.0f));
	});

	const auto rawSource = wld.add();
	const ErasedPairPayload rawInitial{6.0f, 7.0f};
	const bool rawAdded = wld.add_raw(rawSource, pair, &rawInitial, sizeof(rawInitial));
	CHECK(rawAdded);
	if (!rawAdded)
		return;
	CHECK(wld.get<PairType>(rawSource).x == doctest::Approx(6.0f));
	CHECK(wld.get<PairType>(rawSource).y == doctest::Approx(7.0f));
}

TEST_CASE("Erased pair access preserves compile-time relation-owned payload metadata") {
	using PairType = ecs::pair<ErasedPairPayload, ErasedPairTargetTag>;

	TestWorld twld;
	const auto source = wld.add();
	wld.add<PairType>(source, {1.0f, 2.0f});

	const auto relation = wld.add<PairType::rel>().entity;
	const auto target = wld.add<PairType::tgt>().entity;
	const auto pair = (ecs::Entity)ecs::Pair(relation, target);
	CHECK(wld.comp_cache().find_pair_payload(pair)->entity == relation);

	const auto initial = wld.get_raw(source, pair);
	CHECK(initial.valid());
	CHECK(initial.size == sizeof(ErasedPairPayload));
	if (initial.size != sizeof(ErasedPairPayload))
		return;
	CHECK(((const ErasedPairPayload*)initial.data)->x == doctest::Approx(1.0f));

	auto mutableView = wld.mut_raw(source, pair);
	CHECK(mutableView.valid());
	CHECK(mutableView.size == sizeof(ErasedPairPayload));
	if (mutableView.size != sizeof(ErasedPairPayload))
		return;
	((ErasedPairPayload*)mutableView.data)->y = 3.0f;
	wld.modify_raw(source, pair);
	CHECK(wld.get<PairType>(source).y == doctest::Approx(3.0f));

	const ErasedPairPayload replacement{4.0f, 5.0f};
	CHECK(wld.set_raw(source, pair, &replacement, sizeof(replacement)));
	CHECK(wld.get<PairType>(source).x == doctest::Approx(4.0f));
	CHECK(wld.get<PairType>(source).y == doctest::Approx(5.0f));

	uint32_t exactSetCalls = 0;
	const auto onExactSet = wld.observer()
															.event(ecs::ObserverEvent::OnSet)
															.all(pair)
															.on_each([&](ecs::Entity entity) {
																CHECK(entity == source);
																++exactSetCalls;
															})
															.entity();
	(void)onExactSet;
	uint32_t relationWildcardSetCalls = 0;
	const auto onRelationWildcardSet = wld.observer()
																				 .event(ecs::ObserverEvent::OnSet)
																				 .all(ecs::Pair(relation, ecs::All))
																				 .on_each([&](ecs::Entity entity) {
																					 CHECK(entity == source);
																					 ++relationWildcardSetCalls;
																				 })
																				 .entity();
	(void)onRelationWildcardSet;
	uint32_t targetWildcardSetCalls = 0;
	const auto onTargetWildcardSet = wld.observer()
																			 .event(ecs::ObserverEvent::OnSet)
																			 .all(ecs::Pair(ecs::All, target))
																			 .on_each([&](ecs::Entity entity) {
																				 CHECK(entity == source);
																				 ++targetWildcardSetCalls;
																			 })
																			 .entity();
	(void)onTargetWildcardSet;
	uint32_t anyPairSetCalls = 0;
	const auto onAnyPairSet = wld.observer()
																.event(ecs::ObserverEvent::OnSet)
																.all(ecs::Pair(ecs::All, ecs::All))
																.on_each([&](ecs::Entity entity) {
																	CHECK(entity == source);
																	++anyPairSetCalls;
																})
																.entity();
	(void)onAnyPairSet;
	wld.modify_raw(source, pair);
	CHECK(exactSetCalls == 1);
	CHECK(relationWildcardSetCalls == 1);
	CHECK(targetWildcardSetCalls == 1);
	CHECK(anyPairSetCalls == 1);

	auto query = wld.query().all(pair);
	CHECK(query.count() == 1);
	query.each([&](ecs::Iter& it) {
		const auto raw = it.view_raw(0);
		CHECK(raw.size() == it.size());
		if (raw.size() == 0)
			return;
		CHECK(((const ErasedPairPayload*)raw[0].data)->x == doctest::Approx(4.0f));
	});
}

TEST_CASE("Runtime pair payloads use target metadata across erased APIs") {
	constexpr uint32_t PayloadSize = sizeof(float) * 2;
	constexpr uint32_t XOffset = 0;
	constexpr uint32_t YOffset = sizeof(float);
	const ecs::RuntimeFieldInit fields[] = {
			{util::str_view("x"), ecs::F32, XOffset, 0}, {util::str_view("y"), ecs::F32, YOffset, 0}};

	auto write_f32 = [](void* data, uint32_t offset, float value) {
		memcpy((uint8_t*)data + offset, &value, sizeof(value));
	};
	auto read_f32 = [](const void* data, uint32_t offset) {
		float value = 0.0f;
		memcpy(&value, (const uint8_t*)data + offset, sizeof(value));
		return value;
	};

	TestWorld twld;
	ecs::ComponentDesc desc{};
	desc.name = util::str_view("Runtime_Pair_Target");
	desc.size = PayloadSize;
	desc.alig = alignof(float);
	desc.storageType = ecs::DataStorageType::Table;
	desc.runtimeType.typeKind = ecs::RuntimeTypeKind::Struct;
	desc.runtimeType.fields = fields;
	desc.runtimeType.fieldCount = 2;
	auto& targetItem = wld.add(desc);

	const auto relation = wld.add();
	const auto source = wld.add();
	const auto pair = (ecs::Entity)ecs::Pair(relation, targetItem.entity);
	CHECK(wld.comp_cache().find(pair) == nullptr);
	CHECK(wld.comp_cache().find_pair_payload(pair) == &targetItem);

	ecs::ComponentDesc relationTagDesc{};
	relationTagDesc.name = util::str_view("Runtime_Pair_Relation_Tag_Target_Payload");
	relationTagDesc.size = 0;
	relationTagDesc.alig = 1;
	relationTagDesc.storageType = ecs::DataStorageType::Table;
	auto& relationTag = wld.add(relationTagDesc);
	const auto taggedSource = wld.add();
	const auto taggedPair = (ecs::Entity)ecs::Pair(relationTag.entity, targetItem.entity);
	CHECK(wld.comp_cache().find_pair_payload(taggedPair) == &targetItem);
	float taggedInitial[] = {7.0f, 8.0f};
	CHECK(wld.add_raw(taggedSource, taggedPair, taggedInitial, sizeof(taggedInitial)));
	const auto taggedView = wld.get_raw(taggedSource, taggedPair);
	CHECK(taggedView.valid());
	if (taggedView.valid())
		CHECK(read_f32(taggedView.data, YOffset) == doctest::Approx(8.0f));

	float initial[] = {1.0f, 2.0f};
	CHECK(wld.add_raw(source, pair, initial, sizeof(initial)));

	const auto initialView = wld.get_raw(source, pair);
	CHECK(initialView.valid());
	CHECK(initialView.size == PayloadSize);
	if (!initialView.valid())
		return;
	CHECK(read_f32(initialView.data, XOffset) == doctest::Approx(1.0f));

	uint32_t setObserverCalls = 0;
	const auto onSet = wld.observer()
												 .event(ecs::ObserverEvent::OnSet)
												 .all(pair)
												 .on_each([&](ecs::Entity entity) {
													 CHECK(entity == source);
													 ++setObserverCalls;
												 })
												 .entity();
	(void)onSet;

	auto mutableView = wld.mut_raw(source, pair);
	CHECK(mutableView.valid());
	CHECK(mutableView.size == PayloadSize);
	if (!mutableView.valid())
		return;
	write_f32(mutableView.data, YOffset, 3.0f);
	CHECK(setObserverCalls == 0);
	wld.modify_raw(source, pair);
	CHECK(setObserverCalls == 1);

	auto cursor = wld.cursor_mut(source, pair);
	CHECK(cursor.valid());
	CHECK(cursor.type() == pair);
	CHECK(cursor.field(util::str_view("x")));
	CHECK(cursor.f32(4.0f));
	CHECK(setObserverCalls == 2);

	float replacement[] = {5.0f, 6.0f};
	CHECK(wld.set_raw(source, pair, replacement, sizeof(replacement)));
	CHECK(setObserverCalls == 3);

	auto readCursor = wld.cursor(source, pair);
	CHECK(readCursor.valid());
	CHECK(readCursor.type() == pair);
	CHECK(readCursor.field(util::str_view("y")));
	const auto y = readCursor.f32();
	CHECK(y);
	if (y)
		CHECK(y.value == doctest::Approx(6.0f));

	auto exactQuery = wld.query().all(pair);
	CHECK(exactQuery.count() == 1);
	exactQuery.each([&](ecs::Iter& it) {
		const auto raw = it.view_raw(0);
		CHECK(raw.size() == it.size());
		if (raw.size() != it.size() || raw.size() == 0)
			return;
		CHECK(raw[0].valid());
		CHECK(read_f32(raw[0].data, YOffset) == doctest::Approx(6.0f));
	});

	uint32_t relationWildcardRows = 0;
	wld.query().all(ecs::Pair(relation, ecs::All)).each([&](ecs::Entity entity) {
		CHECK(entity == source);
		++relationWildcardRows;
	});
	CHECK(relationWildcardRows == 1);

	uint32_t targetWildcardRows = 0;
	wld.query().all(ecs::Pair(ecs::All, targetItem.entity)).each([&](ecs::Entity entity) {
		const bool expectedEntity = entity == source || entity == taggedSource;
		CHECK(expectedEntity);
		++targetWildcardRows;
	});
	CHECK(targetWildcardRows == 2);

	uint32_t targetWildcardSetRows = 0;
	const auto onTargetWildcardSet = wld.observer()
																			 .event(ecs::ObserverEvent::OnSet)
																			 .all(ecs::Pair(ecs::All, targetItem.entity))
																			 .on_each([&](ecs::Entity entity) {
																				 const bool expectedEntity = entity == source || entity == taggedSource;
																				 CHECK(expectedEntity);
																				 ++targetWildcardSetRows;
																			 })
																			 .entity();
	(void)onTargetWildcardSet;
	wld.modify_raw(source, pair);
	wld.modify_raw(taggedSource, taggedPair);
	CHECK(targetWildcardSetRows == 2);
	CHECK(setObserverCalls == 4);

	uint32_t relationWildcardSetRows = 0;
	const auto onRelationWildcardSet = wld.observer()
																				 .event(ecs::ObserverEvent::OnSet)
																				 .all(ecs::Pair(relation, ecs::All))
																				 .on_each([&](ecs::Entity entity) {
																					 CHECK(entity == source);
																					 ++relationWildcardSetRows;
																				 })
																				 .entity();
	(void)onRelationWildcardSet;
	wld.modify_raw(source, pair);
	CHECK(relationWildcardSetRows == 1);
	CHECK(targetWildcardSetRows == 3);
	CHECK(setObserverCalls == 5);

	uint32_t anyPairSetRows = 0;
	const auto onAnyPairSet = wld.observer()
																.event(ecs::ObserverEvent::OnSet)
																.all(ecs::Pair(ecs::All, ecs::All))
																.on_each([&](ecs::Entity entity) {
																	const bool expectedEntity = entity == source || entity == taggedSource;
																	CHECK(expectedEntity);
																	++anyPairSetRows;
																})
																.entity();
	(void)onAnyPairSet;
	wld.modify_raw(source, pair);
	wld.modify_raw(taggedSource, taggedPair);
	CHECK(anyPairSetRows == 2);
	CHECK(relationWildcardSetRows == 2);
	CHECK(targetWildcardSetRows == 5);
	CHECK(setObserverCalls == 6);
}

TEST_CASE("Runtime pair payloads use relation metadata across erased APIs") {
	constexpr uint32_t PayloadSize = sizeof(float) * 3;
	constexpr uint32_t XOffset = 0;
	constexpr uint32_t YOffset = sizeof(float);
	constexpr uint32_t ZOffset = sizeof(float) * 2;
	const ecs::RuntimeFieldInit fields[] = {
			{util::str_view("x"), ecs::F32, XOffset, 0},
			{util::str_view("y"), ecs::F32, YOffset, 0},
			{util::str_view("z"), ecs::F32, ZOffset, 0}};

	auto write_f32 = [](void* data, uint32_t offset, float value) {
		memcpy((uint8_t*)data + offset, &value, sizeof(value));
	};
	auto read_f32 = [](const void* data, uint32_t offset) {
		float value = 0.0f;
		memcpy(&value, (const uint8_t*)data + offset, sizeof(value));
		return value;
	};

	static ecs::Entity expectedRelation = ecs::EntityBad;
	static uint32_t ctorCalls = 0;
	static uint32_t dtorCalls = 0;
	static uint32_t addHookCalls = 0;
	static uint32_t delHookCalls = 0;
	static uint32_t setHookCalls = 0;
	ctorCalls = dtorCalls = addHookCalls = delHookCalls = setHookCalls = 0;

	TestWorld twld;
	ecs::ComponentDesc desc{};
	desc.name = util::str_view("Runtime_Pair_Relation");
	desc.size = PayloadSize;
	desc.alig = alignof(float);
	desc.storageType = ecs::DataStorageType::Table;
	desc.runtimeType.typeKind = ecs::RuntimeTypeKind::Struct;
	desc.runtimeType.fields = fields;
	desc.runtimeType.fieldCount = 3;
	desc.funcCtor = [](void* data, uint32_t count) {
		++ctorCalls;
		memset(data, 0, (uintptr_t)PayloadSize * count);
	};
	desc.funcDtor = [](void*, uint32_t) {
		++dtorCalls;
	};
	auto& relation = wld.add(desc);
	expectedRelation = relation.entity;

	ecs::ComponentDesc targetDesc{};
	targetDesc.name = util::str_view("Runtime_Pair_Competing_Target_Metadata");
	targetDesc.size = sizeof(uint64_t);
	targetDesc.alig = alignof(uint64_t);
	targetDesc.storageType = ecs::DataStorageType::Table;
	auto& targetItem = wld.add(targetDesc);
	const auto target = targetItem.entity;
	const auto otherTarget = wld.add();
	const auto pair = (ecs::Entity)ecs::Pair(relation.entity, target);
	const auto otherPair = (ecs::Entity)ecs::Pair(relation.entity, otherTarget);
	const auto source = wld.add();
	const auto otherSource = wld.add();

	CHECK(wld.comp_cache().find(pair) == nullptr);
	CHECK(wld.comp_cache().find_pair_payload(pair) == &relation);
	CHECK(wld.comp_cache().find_pair_payload(pair) != &targetItem);
	CHECK(wld.comp_cache().find_pair_payload(otherPair) == &relation);

#if GAIA_ENABLE_ADD_DEL_HOOKS
	auto& hooks = ecs::ComponentCache::hooks(relation);
	hooks.func_add = [](const ecs::World&, const ecs::ComponentCacheItem& item, ecs::Entity entity) {
		CHECK(item.entity == expectedRelation);
		CHECK(entity != ecs::EntityBad);
		++addHookCalls;
	};
	hooks.func_del = [](const ecs::World&, const ecs::ComponentCacheItem& item, ecs::Entity entity) {
		CHECK(item.entity == expectedRelation);
		CHECK(entity != ecs::EntityBad);
		++delHookCalls;
	};
#endif
#if GAIA_ENABLE_SET_HOOKS
	ecs::ComponentCache::hooks(relation).func_set = [](const ecs::World&, const ecs::ComponentRecord& rec, ecs::Chunk&) {
		CHECK(rec.pItem != nullptr);
		if (rec.pItem != nullptr)
			CHECK(rec.pItem->entity == expectedRelation);
		++setHookCalls;
	};
#endif

	uint32_t setObserverCalls = 0;
	const auto onSet = wld.observer()
												 .event(ecs::ObserverEvent::OnSet)
												 .all(pair)
												 .on_each([&](ecs::Entity entity) {
													 CHECK(entity == source);
													 ++setObserverCalls;
												 })
												 .entity();
	(void)onSet;

	float initial[] = {1.0f, 2.0f, 3.0f};
	const bool added = wld.add_raw(source, pair, initial, sizeof(initial));
	CHECK(added);
	if (!added)
		return;
	CHECK(ctorCalls == 1);
#if GAIA_ENABLE_ADD_DEL_HOOKS
	CHECK(addHookCalls == 1);
#endif

	const auto initialView = wld.get_raw(source, pair);
	CHECK(initialView.valid());
	if (!initialView.valid())
		return;
	CHECK(initialView.size == PayloadSize);
	CHECK(read_f32(initialView.data, XOffset) == doctest::Approx(1.0f));

	auto mutableView = wld.mut_raw(source, pair);
	CHECK(mutableView.valid());
	if (!mutableView.valid())
		return;
	write_f32(mutableView.data, YOffset, 4.0f);
	CHECK(setObserverCalls == 0);
	wld.modify_raw(source, pair);
	CHECK(setObserverCalls == 1);
#if GAIA_ENABLE_SET_HOOKS
	CHECK(setHookCalls == 1);
#endif

	float replacement[] = {5.0f, 6.0f, 7.0f};
	CHECK(wld.set_raw(source, pair, replacement, sizeof(replacement)));
	CHECK(setObserverCalls == 2);

	auto readCursor = wld.cursor(source, pair);
	CHECK(readCursor.valid());
	CHECK(readCursor.type() == pair);
	CHECK(readCursor.field(util::str_view("x")));
	const auto x = readCursor.f32();
	CHECK(x);
	CHECK(x.value == doctest::Approx(5.0f));

	auto cursor = wld.cursor_mut(source, pair);
	CHECK(cursor.valid());
	if (!cursor.valid())
		return;
	CHECK(cursor.type() == pair);
	CHECK(cursor.field(util::str_view("z")));
	CHECK(cursor.f32(8.0f));
	CHECK(setObserverCalls == 3);
#if GAIA_ENABLE_SET_HOOKS
	CHECK(setHookCalls == 3);
#endif

	uint32_t relationWildcardSetCalls = 0;
	const auto onRelationWildcardSet = wld.observer()
																				 .event(ecs::ObserverEvent::OnSet)
																				 .all(ecs::Pair(relation.entity, ecs::All))
																				 .on_each([&](ecs::Entity entity) {
																					 CHECK(entity == source);
																					 ++relationWildcardSetCalls;
																				 })
																				 .entity();
	(void)onRelationWildcardSet;
	uint32_t targetWildcardSetCalls = 0;
	const auto onTargetWildcardSet = wld.observer()
																			 .event(ecs::ObserverEvent::OnSet)
																			 .all(ecs::Pair(ecs::All, target))
																			 .on_each([&](ecs::Entity entity) {
																				 CHECK(entity == source);
																				 ++targetWildcardSetCalls;
																			 })
																			 .entity();
	(void)onTargetWildcardSet;
	uint32_t anyPairSetCalls = 0;
	const auto onAnyPairSet = wld.observer()
																.event(ecs::ObserverEvent::OnSet)
																.all(ecs::Pair(ecs::All, ecs::All))
																.on_each([&](ecs::Entity entity) {
																	CHECK(entity == source);
																	++anyPairSetCalls;
																})
																.entity();
	(void)onAnyPairSet;
	wld.modify_raw(source, pair);
	CHECK(relationWildcardSetCalls == 1);
	CHECK(targetWildcardSetCalls == 1);
	CHECK(anyPairSetCalls == 1);
	CHECK(setObserverCalls == 4);
#if GAIA_ENABLE_SET_HOOKS
	CHECK(setHookCalls == 4);
#endif

	float otherInitial[] = {10.0f, 11.0f, 12.0f};
	const bool otherAdded = wld.add_raw(otherSource, otherPair, otherInitial, sizeof(otherInitial));
	CHECK(otherAdded);
	if (!otherAdded)
		return;
	auto fixedQuery = wld.query().all(pair);
	CHECK(fixedQuery.count() == 1);
	fixedQuery.each([&](ecs::Iter& it) {
		const auto raw = it.view_raw(0);
		CHECK(raw.size() == it.size());
		if (raw.size() != it.size())
			return;
		GAIA_FOR(it.size()) CHECK(raw[i].valid());
	});

	uint32_t wildcardRows = 0;
	auto wildcardQuery = wld.query().all(ecs::Pair(relation.entity, ecs::All));
	wildcardQuery.each([&](ecs::Entity) {
		++wildcardRows;
	});
	CHECK(wildcardRows == 2);
	CHECK(setObserverCalls == 4);
}

TEST_CASE("Runtime pair SoA fields expose direct field views and cursors") {
	constexpr uint32_t XOffset = 0;
	constexpr uint32_t CountOffset = sizeof(float);
	const uint16_t soaSizes[] = {sizeof(float), sizeof(uint32_t)};
	const ecs::RuntimeFieldInit fields[] = {
			{util::str_view("x"), ecs::F32, XOffset, 0}, {util::str_view("count"), ecs::U32, CountOffset, 0}};

	TestWorld twld;
	ecs::ComponentDesc desc{};
	desc.name = util::str_view("Runtime_Pair_SoA_Relation");
	desc.size = sizeof(float) + sizeof(uint32_t);
	desc.alig = alignof(float);
	desc.storageType = ecs::DataStorageType::Table;
	desc.soa = 2;
	desc.pSoaSizes = soaSizes;
	desc.runtimeType.typeKind = ecs::RuntimeTypeKind::Struct;
	desc.runtimeType.fields = fields;
	desc.runtimeType.fieldCount = 2;
	auto& relation = wld.add(desc);

	const auto source = wld.add();
	const auto target = wld.add();
	const auto pairDesc = ecs::Pair(relation.entity, target);
	const auto pair = (ecs::Entity)pairDesc;
	wld.add(source, pairDesc);

	CHECK_FALSE(wld.get_raw(source, pair).valid());
	CHECK_FALSE(wld.mut_raw(source, pair).valid());

	auto xMut = wld.mut_raw_field(source, pair, 0);
	CHECK(xMut.valid());
	CHECK(xMut.size == sizeof(float));
	if (!xMut.valid())
		return;
	*(float*)xMut.data = 1.25f;

	auto countMut = wld.mut_raw_field(source, pair, 1);
	CHECK(countMut.valid());
	CHECK(countMut.size == sizeof(uint32_t));
	if (!countMut.valid())
		return;
	*(uint32_t*)countMut.data = 7;

	uint32_t setObserverCalls = 0;
	const auto onSet = wld.observer()
												 .event(ecs::ObserverEvent::OnSet)
												 .all(pair)
												 .on_each([&](ecs::Entity entity) {
													 CHECK(entity == source);
													 ++setObserverCalls;
												 })
												 .entity();
	(void)onSet;

	wld.modify_raw(source, pair);
	CHECK(setObserverCalls == 1);

	const auto xRead = wld.get_raw_field(source, pair, 0);
	CHECK(xRead.valid());
	CHECK(xRead.size == sizeof(float));
	if (!xRead.valid())
		return;
	CHECK(*(const float*)xRead.data == doctest::Approx(1.25f));

	const auto countRead = wld.get_raw_field(source, pair, 1);
	CHECK(countRead.valid());
	CHECK(countRead.size == sizeof(uint32_t));
	if (!countRead.valid())
		return;
	CHECK(*(const uint32_t*)countRead.data == 7);
	CHECK_FALSE(wld.get_raw_field(source, pair, 2).valid());

	auto cursor = wld.cursor_mut(source, pair);
	CHECK(cursor.valid());
	CHECK(cursor.type() == pair);
	CHECK(cursor.field(util::str_view("x")));
	CHECK(cursor.f32(2.5f));
	CHECK(setObserverCalls == 2);

	auto readCursor = wld.cursor(source, pair);
	CHECK(readCursor.valid());
	CHECK(readCursor.type() == pair);
	CHECK(readCursor.field(util::str_view("x")));
	const auto x = readCursor.f32();
	CHECK(x);
	if (x)
		CHECK(x.value == doctest::Approx(2.5f));

	CHECK(wld.acc(source).get_raw_field(pair, 1).valid());
	CHECK(wld.acc_mut(source).mut_raw_field(pair, 1).valid());

	ecs::ComponentDesc targetDesc = desc;
	targetDesc.name = util::str_view("Runtime_Pair_SoA_Target");
	auto& targetItem = wld.add(targetDesc);
	const auto targetRelation = wld.add();
	const auto targetSource = wld.add();
	const auto targetOwnedPairDesc = ecs::Pair(targetRelation, targetItem.entity);
	const auto targetOwnedPair = (ecs::Entity)targetOwnedPairDesc;
	CHECK(wld.comp_cache().find_pair_payload(targetOwnedPair) == &targetItem);
	wld.add(targetSource, targetOwnedPairDesc);

	uint32_t targetOwnedExactSetCalls = 0;
	const auto targetOwnedExactSet = wld.observer()
																			 .event(ecs::ObserverEvent::OnSet)
																			 .all(targetOwnedPair)
																			 .on_each([&](ecs::Entity entity) {
																				 CHECK(entity == targetSource);
																				 ++targetOwnedExactSetCalls;
																			 })
																			 .entity();
	(void)targetOwnedExactSet;
	uint32_t targetOwnedRelationWildcardSetCalls = 0;
	const auto targetOwnedRelationWildcardSet = wld.observer()
																									.event(ecs::ObserverEvent::OnSet)
																									.all(ecs::Pair(targetRelation, ecs::All))
																									.on_each([&](ecs::Entity entity) {
																										CHECK(entity == targetSource);
																										++targetOwnedRelationWildcardSetCalls;
																									})
																									.entity();
	(void)targetOwnedRelationWildcardSet;
	uint32_t targetOwnedTargetWildcardSetCalls = 0;
	const auto targetOwnedTargetWildcardSet = wld.observer()
																								.event(ecs::ObserverEvent::OnSet)
																								.all(ecs::Pair(ecs::All, targetItem.entity))
																								.on_each([&](ecs::Entity entity) {
																									CHECK(entity == targetSource);
																									++targetOwnedTargetWildcardSetCalls;
																								})
																								.entity();
	(void)targetOwnedTargetWildcardSet;
	uint32_t targetOwnedAnyPairSetCalls = 0;
	const auto targetOwnedAnyPairSet = wld.observer()
																				 .event(ecs::ObserverEvent::OnSet)
																				 .all(ecs::Pair(ecs::All, ecs::All))
																				 .on_each([&](ecs::Entity entity) {
																					 CHECK(entity == targetSource);
																					 ++targetOwnedAnyPairSetCalls;
																				 })
																				 .entity();
	(void)targetOwnedAnyPairSet;

	CHECK_FALSE(wld.get_raw(targetSource, targetOwnedPair).valid());
	CHECK_FALSE(wld.mut_raw(targetSource, targetOwnedPair).valid());

	auto targetXMut = wld.mut_raw_field(targetSource, targetOwnedPair, 0);
	CHECK(targetXMut.valid());
	CHECK(targetXMut.size == sizeof(float));
	if (!targetXMut.valid())
		return;
	*(float*)targetXMut.data = 4.5f;
	CHECK(targetOwnedExactSetCalls == 0);
	CHECK(targetOwnedRelationWildcardSetCalls == 0);
	CHECK(targetOwnedTargetWildcardSetCalls == 0);
	CHECK(targetOwnedAnyPairSetCalls == 0);
	wld.modify_raw(targetSource, targetOwnedPair);
	CHECK(targetOwnedExactSetCalls == 1);
	CHECK(targetOwnedRelationWildcardSetCalls == 1);
	CHECK(targetOwnedTargetWildcardSetCalls == 1);
	CHECK(targetOwnedAnyPairSetCalls == 1);

	const auto targetXRead = wld.get_raw_field(targetSource, targetOwnedPair, 0);
	CHECK(targetXRead.valid());
	CHECK(targetXRead.size == sizeof(float));
	if (!targetXRead.valid())
		return;
	CHECK(*(const float*)targetXRead.data == doctest::Approx(4.5f));

	auto targetCursor = wld.cursor_mut(targetSource, targetOwnedPair);
	CHECK(targetCursor.valid());
	CHECK(targetCursor.type() == targetOwnedPair);
	CHECK(targetCursor.field(util::str_view("count")));
	CHECK(targetCursor.u32(42));
	CHECK(targetOwnedExactSetCalls == 2);
	CHECK(targetOwnedRelationWildcardSetCalls == 2);
	CHECK(targetOwnedTargetWildcardSetCalls == 2);
	CHECK(targetOwnedAnyPairSetCalls == 2);
	const auto targetCountRead = wld.get_raw_field(targetSource, targetOwnedPair, 1);
	CHECK(targetCountRead.valid());
	if (targetCountRead.valid())
		CHECK(*(const uint32_t*)targetCountRead.data == 42);
}

TEST_CASE("Exact pair records - typed payload access") {
	TestWorld twld;

	const auto relation = wld.add();
	const auto target = wld.add();
	const auto source = wld.add();
	const auto pairDesc = ecs::Pair(relation, target);
	const auto pair = pairDesc;
	wld.add(source, pairDesc);

	wld.add<Position>(pair, {1.0f, 2.0f, 3.0f});
	CHECK(wld.has<Position>(pair));
	{
		const auto& value = wld.get<Position>(pair);
		CHECK(value.x == 1.0f);
		CHECK(value.y == 2.0f);
		CHECK(value.z == 3.0f);
	}

#if GAIA_OBSERVERS_ENABLED && GAIA_ENABLE_HOOKS
	uint32_t onSetHits = 0;
	const auto onSetObserver = wld.observer()
																 .event(ecs::ObserverEvent::OnSet)
																 .all<Position>()
																 .on_each([&](ecs::Entity entity, const Position&) {
																	 CHECK(entity == (ecs::Entity)pair);
																	 ++onSetHits;
																 })
																 .entity();
	(void)onSetObserver;
#endif

	wld.sset<Position>(pair).x = 4.0f;
	wld.acc_mut(pair).sset<Position>({4.0f, 5.0f, 6.0f});
	{
		const auto value = wld.acc(pair).get<Position>();
		CHECK(value.x == 4.0f);
		CHECK(value.y == 5.0f);
		CHECK(value.z == 6.0f);
	}
	{
		auto value = wld.set<Position>(pair);
		value.z = 7.0f;
	}
#if GAIA_OBSERVERS_ENABLED && GAIA_ENABLE_HOOKS
	CHECK(onSetHits == 1);
#endif
	wld.modify<Position, false>(pair);
#if GAIA_OBSERVERS_ENABLED && GAIA_ENABLE_HOOKS
	CHECK(onSetHits == 1);
	wld.modify<Position, true>(pair);
	CHECK(onSetHits == 2);
#endif
	CHECK(wld.get<Position>(pair).z == 7.0f);

	uint32_t queryMatches = 0;
	wld.query().all<Position&>().each([&](ecs::Entity entity, Position& value) {
		CHECK(entity == (ecs::Entity)pair);
		value.y = 8.0f;
		++queryMatches;
	});
	CHECK(queryMatches == 1);
	CHECK(wld.get<Position>(pair).y == 8.0f);

	using PairPayloadType = ecs::pair<ErasedPairRelationTag, ErasedPairPayload>;
	wld.add<PairPayloadType>(pair, {14.0f, 15.0f});
	const auto& pairPayload = wld.get<PairPayloadType>(pair);
	CHECK(pairPayload.x == 14.0f);
	CHECK(pairPayload.y == 15.0f);

	wld.add<PositionSparse>(pair, {16.0f, 17.0f, 18.0f});
	CHECK(wld.has<PositionSparse>(pair));
	wld.sset<PositionSparse>(pair).x = 19.0f;
	{
		auto value = wld.set<PositionSparse>(pair);
		value.y = 20.0f;
	}
	wld.modify<PositionSparse, false>(pair);
	const auto& sparseValue = wld.get<PositionSparse>(pair);
	CHECK(sparseValue.x == 19.0f);
	CHECK(sparseValue.y == 20.0f);
	CHECK(sparseValue.z == 18.0f);

	const auto position = wld.get<Position>();
	wld.del<Position>(pair);
	wld.add<Position>(pair, position, {9.0f, 10.0f, 11.0f});
	{
		const auto& value = wld.get<Position>(pair, position);
		CHECK(value.x == 9.0f);
		CHECK(value.y == 10.0f);
		CHECK(value.z == 11.0f);
	}
	wld.sset<Position>(pair, position).x = 12.0f;
	{
		auto value = wld.set<Position>(pair, position);
		value.y = 13.0f;
	}
	wld.modify<Position, false>(pair, position);
	{
		const auto& value = wld.get<Position>(pair, position);
		CHECK(value.x == 12.0f);
		CHECK(value.y == 13.0f);
		CHECK(value.z == 11.0f);
	}
}

TEST_CASE("Exact pair records - fixed query source") {
	TestWorld twld;

	const auto relation = wld.add();
	const auto target = wld.add();
	const auto owner = wld.add();
	const auto pair = ecs::Pair(relation, target);
	wld.add(owner, pair);

	const auto entityA = wld.add();
	const auto entityB = wld.add();
	wld.add<Position>(entityA, {1.0f, 2.0f, 3.0f});
	wld.add<Position>(entityB, {4.0f, 5.0f, 6.0f});

	auto query = wld.query().all<Position>().all<Scale>(ecs::QueryTermOptions{}.src(pair));
	CHECK(query.count() == 0);
	wld.add<Scale>(pair, {7.0f, 8.0f, 9.0f});
	CHECK(query.count() == 2);
	uint32_t hits = 0;
	query.each([&](const Position&) {
		++hits;
	});
	CHECK(hits == 2);
	CHECK(wld.get<Scale>(pair).x == 7.0f);
	wld.del<Scale>(pair);
	CHECK(query.count() == 0);
}

TEST_CASE("Typed pairs with sparse payload types use sparse payload storage") {
	TestWorld twld;

	using RelationSparsePair = ecs::pair<PositionSparse, ErasedPairTargetTag>;
	const auto sparseRelation = wld.add<PositionSparse>().entity;
	wld.add(sparseRelation, ecs::Exclusive);
	wld.add(sparseRelation, ecs::DontFragment);
	const auto relationSparseEntity = wld.add();
	const auto* pRelationArchetypeBefore = wld.fetch(relationSparseEntity).pArchetype;
	wld.add<RelationSparsePair>(relationSparseEntity, {4.0f, 5.0f, 6.0f});
	const auto relationSparsePair = ecs::Pair(sparseRelation, wld.get<ErasedPairTargetTag>());
	CHECK(wld.has<RelationSparsePair>(relationSparseEntity));
	CHECK(wld.fetch(relationSparseEntity).pArchetype == pRelationArchetypeBefore);
	CHECK_FALSE(wld.get_chunk(relationSparseEntity)->has(relationSparsePair));
	CHECK(wld.get<RelationSparsePair>(relationSparseEntity).z == doctest::Approx(6.0f));
	CHECK(wld.query().all<RelationSparsePair>().count() == 1);
	wld.del<RelationSparsePair>(relationSparseEntity);
	CHECK_FALSE(wld.has<RelationSparsePair>(relationSparseEntity));

	using SparsePair = ecs::pair<ErasedPairRelationTag, PositionSparse>;
	const auto relation = wld.add<ErasedPairRelationTag>().entity;
	const auto entity = wld.add();
	wld.add<SparsePair>(entity, {1.0f, 2.0f, 3.0f});
	CHECK(wld.has<SparsePair>(entity));
	const auto sparsePair = ecs::Pair(relation, wld.get<PositionSparse>());
	CHECK(wld.get_chunk(entity)->has(sparsePair));
	CHECK(wld.get<PositionSparse>(entity, sparsePair).x == doctest::Approx(1.0f));
	const auto& value = wld.get<SparsePair>(entity);
	CHECK(value.x == doctest::Approx(1.0f));
	CHECK(value.y == doctest::Approx(2.0f));
	CHECK(value.z == doctest::Approx(3.0f));

	const auto raw = wld.get_raw(entity, sparsePair);
	CHECK(raw.valid());
	CHECK(raw.size == sizeof(PositionSparse));
	CHECK(((const PositionSparse*)raw.data)->z == doctest::Approx(3.0f));

	auto query = wld.query().all<SparsePair>();
	CHECK(query.count() == 1);
	bool visited = false;
	query.each([&](ecs::Iter& it) {
		auto view = it.view_any<SparsePair>();
		GAIA_EACH(it) {
			CHECK(view[i].y == doctest::Approx(2.0f));
			visited = true;
		}
	});
	CHECK(visited);

	auto mutableQuery = wld.query().all<SparsePair&>();
	mutableQuery.each([&](ecs::Iter& it) {
		auto view = it.view_any_mut<SparsePair>();
		GAIA_EACH(it)
		view[i].x += 10.0f;
	});
	CHECK(wld.get<SparsePair>(entity).x == doctest::Approx(11.0f));
	wld.del<SparsePair>(entity);
	CHECK_FALSE(wld.has<SparsePair>(entity));
	CHECK(query.count() == 0);

	using ConstructedPair = ecs::pair<ErasedPairRelationTag, SparsePairConstructed>;
	const auto constructedEntity = wld.add();
	const auto constructedPair = ecs::Pair(wld.get<ConstructedPair::rel>(), wld.add<ConstructedPair::tgt>().entity);
	wld.add(constructedEntity, constructedPair);
	CHECK(wld.get<ConstructedPair>(constructedEntity).value == 42);
}

TEST_CASE("Exact pair records - sparse payload identity and deletion") {
	TestWorld twld;

	const auto sparse = wld.add<PositionSparse>().entity;
	wld.add(sparse, ecs::DontFragment);
	const auto relation = wld.add();
	const auto target = wld.add();
	const auto ownerA = wld.add();
	const auto pair = ecs::Pair(relation, target);
	wld.add(ownerA, pair);
	wld.add<PositionSparse>(relation, {1.0f, 2.0f, 3.0f});
	CHECK_FALSE(wld.has<PositionSparse>(pair));
	wld.add<PositionSparse>(pair, {4.0f, 5.0f, 6.0f});
	CHECK(wld.has<PositionSparse>(pair));
	CHECK(wld.get<PositionSparse>(relation).x == 1.0f);
	CHECK(wld.get<PositionSparse>(pair).x == 4.0f);

	auto query = wld.query().all<PositionSparse>();
	CHECK(query.count() == 2);
	bool foundRelation = false;
	bool foundPair = false;
	query.each([&](ecs::Entity entity) {
		foundRelation |= entity == relation;
		foundPair |= entity == pair;
		const auto& value = wld.get<PositionSparse>(entity);
		if (entity == relation)
			CHECK(value.x == doctest::Approx(1.0f));
		else if (entity == pair)
			CHECK(value.x == doctest::Approx(4.0f));
	});
	CHECK(foundRelation);
	CHECK(foundPair);
	float sparseSum = 0.0f;
	query.each([&](const PositionSparse& value) {
		sparseSum += value.x;
	});
	CHECK(sparseSum == doctest::Approx(5.0f));
	cnt::darr<PositionSparse> sparseValues;
	query.arr(sparseValues);
	CHECK(sparseValues.size() == 2);
	float sparseArraySum = 0.0f;
	for (const auto& value: sparseValues)
		sparseArraySum += value.x;
	CHECK(sparseArraySum == doctest::Approx(5.0f));

	wld.add<Position>(relation, {10.0f, 11.0f, 12.0f});
	wld.add<Position>(pair, {40.0f, 41.0f, 42.0f});
	auto mixedQuery = wld.query().all<Position>().all<PositionSparse>();
	cnt::darr<Position> positions;
	mixedQuery.arr(positions);
	CHECK(positions.size() == 2);
	float positionArraySum = 0.0f;
	for (const auto& value: positions)
		positionArraySum += value.x;
	CHECK(positionArraySum == doctest::Approx(50.0f));

	wld.query().all<PositionSparse&>().each([](PositionSparse& value) {
		value.z += 1.0f;
	});
	CHECK(wld.get<PositionSparse>(relation).z == 4.0f);
	CHECK(wld.get<PositionSparse>(pair).z == 7.0f);

	wld.del(pair);
	wld.update();
	CHECK_FALSE(wld.has(pair));
	CHECK(wld.has<PositionSparse>(relation));
	CHECK(wld.get<PositionSparse>(relation).x == 1.0f);
	CHECK(query.count() == 1);
}

TEST_CASE("Exact pair records - runtime sparse payload identity and deletion") {
	TestWorld twld;

	const auto& runtimeComp = add_runtime_component(
			wld, "Exact_Pair_Runtime_Sparse_Position", (uint32_t)sizeof(Position), ecs::DataStorageType::Sparse,
			(uint32_t)alignof(Position));
	wld.add(runtimeComp.entity, ecs::DontFragment);
	const auto relation = wld.add();
	const auto target = wld.add();
	const auto owner = wld.add();
	const auto pair = ecs::Pair(relation, target);
	wld.add(owner, pair);

	const Position relationValue{1.0f, 2.0f, 3.0f};
	CHECK(wld.add_raw(relation, runtimeComp.entity, &relationValue, (uint32_t)sizeof(relationValue)));
	CHECK_FALSE(wld.has(pair, runtimeComp.entity));
	const Position pairValue{4.0f, 5.0f, 6.0f};
	CHECK(wld.add_raw(pair, runtimeComp.entity, &pairValue, (uint32_t)sizeof(pairValue)));
	CHECK(wld.has(pair, runtimeComp.entity));
	CHECK(wld.get<Position>(relation, runtimeComp.entity).x == 1.0f);
	CHECK(wld.get<Position>(pair, runtimeComp.entity).x == 4.0f);

	auto query = wld.query().all(runtimeComp.entity);
	CHECK(query.count() == 2);
	bool foundRelation = false;
	bool foundPair = false;
	query.each([&](ecs::Entity entity) {
		foundRelation |= entity == relation;
		foundPair |= entity == pair;
	});
	CHECK(foundRelation);
	CHECK(foundPair);

	wld.del(pair);
	wld.update();
	CHECK_FALSE(wld.has(pair));
	CHECK(wld.has(relation, runtimeComp.entity));
	CHECK(wld.get<Position>(relation, runtimeComp.entity).x == 1.0f);
	CHECK(query.count() == 1);
}

TEST_CASE("Exact pair records - recreate after deletion") {
	TestWorld twld;

	const auto relation = wld.add();
	const auto target = wld.add();
	const auto ownerA = wld.add();
	const auto pair = ecs::Pair(relation, target);
	wld.add(ownerA, pair);
	wld.add<Position>(pair, {1.0f, 2.0f, 3.0f});
	auto query = wld.query().all<Position>();
	CHECK(query.count() == 1);

	wld.del(pair);
	wld.update();
	CHECK_FALSE(wld.has(pair));
	CHECK_FALSE(wld.has(ownerA, pair));
	CHECK(query.count() == 0);

	const auto ownerB = wld.add();
	wld.add(ownerB, pair);
	CHECK(wld.has(pair));
	CHECK(wld.has(ownerB, pair));
	CHECK(wld.target(ownerB, relation) == target);
	CHECK_FALSE(wld.has<Position>(pair));
	CHECK(query.count() == 0);
	wld.update();
	CHECK(wld.has(pair));
	CHECK(wld.has(ownerB, pair));

	wld.add<Position>(pair, {4.0f, 5.0f, 6.0f});
	CHECK(wld.get<Position>(pair).x == 4.0f);
	CHECK(query.count() == 1);

	wld.del(pair);
	CHECK_FALSE(wld.has(pair));
	CHECK(query.count() == 0);
	const auto ownerC = wld.add();
	wld.add(ownerC, pair);
	CHECK(wld.has(pair));
	CHECK(wld.has(ownerC, pair));
	CHECK_FALSE(wld.has<Position>(pair));
	wld.update();
	CHECK(wld.has(pair));
	CHECK(wld.has(ownerC, pair));
}

TEST_CASE("Exact pair records - enable state and chunk lookup") {
	TestWorld twld;

	const auto relation = wld.add();
	const auto targetA = wld.add();
	const auto targetB = wld.add();
	const auto source = wld.add();
	const auto pairA = ecs::Pair(relation, targetA);
	const auto pairB = ecs::Pair(relation, targetB);
	wld.add(source, pairA);
	wld.add(source, pairB);
	wld.add<Position>(pairA, {1.0f, 2.0f, 3.0f});
	wld.add<Position>(pairB, {4.0f, 5.0f, 6.0f});

	uint32_t rowA = BadIndex;
	auto* pChunkA = wld.get_chunk(pairA, rowA);
	CHECK(pChunkA != nullptr);
	CHECK(pChunkA == wld.get_chunk(pairA));
	CHECK(pChunkA->entity_view()[rowA] == (ecs::Entity)pairA);
	CHECK(wld.enabled(pairA));
	CHECK(wld.enabled(pairB));
	CHECK(wld.enabled(relation));
	CHECK(wld.query().all<Position>().count() == 2);

	wld.enable(pairA, false);
	CHECK_FALSE(wld.enabled(pairA));
	CHECK(wld.enabled(pairB));
	CHECK(wld.enabled(relation));
	CHECK(wld.query().all<Position>().count() == 1);

	rowA = BadIndex;
	pChunkA = wld.get_chunk(pairA, rowA);
	CHECK(pChunkA != nullptr);
	CHECK(pChunkA->entity_view()[rowA] == (ecs::Entity)pairA);

	wld.enable(pairA, true);
	CHECK(wld.enabled(pairA));
	CHECK(wld.enabled(pairB));
	CHECK(wld.enabled(relation));
	CHECK(wld.query().all<Position>().count() == 2);
}

TEST_CASE("Exact pair records - hierarchy enable state") {
	TestWorld twld;

	const auto relation = wld.add();
	const auto target = wld.add();
	const auto source = wld.add();
	const auto parent = wld.add();
	const auto grandparent = wld.add();
	const auto pair = ecs::Pair(relation, target);
	wld.add(source, pair);
	wld.child(pair, parent);
	wld.add(parent, ecs::Pair(ecs::ChildOf, grandparent));

	CHECK(wld.is_child(pair, parent));
	CHECK_FALSE(wld.is_child(relation, parent));
	const auto& constWorld = wld;
	CHECK(constWorld.is_child(pair, parent));
	CHECK(wld.enabled_hierarchy(pair, ecs::ChildOf));

	wld.enable(pair, false);
	CHECK_FALSE(wld.enabled_hierarchy(pair, ecs::ChildOf));
	wld.enable(pair, true);

	wld.enable(parent, false);
	CHECK_FALSE(wld.enabled_hierarchy(pair, ecs::ChildOf));
	wld.enable(parent, true);

	wld.enable(grandparent, false);
	CHECK_FALSE(wld.enabled_hierarchy(pair, ecs::ChildOf));
	wld.enable(grandparent, true);

	CHECK(wld.enabled_hierarchy(pair, ecs::ChildOf));
}

TEST_CASE("Exact pair records - Entity-typed pair sources receive relationships") {
	TestWorld twld;

	const auto relation = wld.add();
	const auto target = wld.add();
	const auto source = wld.add();
	const auto parent = wld.add();
	const auto pair = ecs::Pair(relation, target);
	wld.add(source, pair);

	const ecs::Entity pairEntity = pair;
	wld.child(pairEntity, parent);
	CHECK(wld.is_child(pair, parent));
	CHECK_FALSE(wld.is_child(relation, parent));
	CHECK(wld.has(pair, ecs::Pair(ecs::ChildOf, parent)));
	CHECK_FALSE(wld.has(relation, ecs::Pair(ecs::ChildOf, parent)));

	wld.add<Position>(pairEntity, {1.0f, 2.0f, 3.0f});
	CHECK(wld.get<Position>(pairEntity).x == doctest::Approx(1.0f));
	CHECK_FALSE(wld.has<Position>(relation));
	wld.acc_mut(pairEntity).sset<Position>({4.0f, 5.0f, 6.0f});
	CHECK(wld.get<Position>(pair).z == doctest::Approx(6.0f));
}

TEST_CASE("Exact pair records - Entity-typed enable, modify, and add_n") {
	TestWorld twld;

	const auto relation = wld.add();
	const auto target = wld.add();
	const auto source = wld.add();
	const auto pair = ecs::Pair(relation, target);
	wld.add(source, pair);
	wld.add<Position>(pair, {1.0f, 2.0f, 3.0f});

	const ecs::Entity pairEntity = pair;

	uint32_t row = BadIndex;
	auto* pChunk = wld.get_chunk(pairEntity, row);
	CHECK(pChunk != nullptr);
	CHECK(pChunk == wld.get_chunk(pair));
	CHECK(pChunk->entity_view()[row] == pairEntity);
	CHECK(wld.enabled(pairEntity));
	CHECK(wld.enabled(relation));
	CHECK(wld.query().all<Position>().count() == 1);

	wld.enable(pairEntity, false);
	CHECK_FALSE(wld.enabled(pairEntity));
	CHECK_FALSE(wld.enabled(pair));
	CHECK(wld.enabled(relation));
	CHECK(wld.query().all<Position>().count() == 0);

	wld.enable(pairEntity, true);
	CHECK(wld.enabled(pairEntity));
	CHECK(wld.enabled(relation));
	CHECK(wld.query().all<Position>().count() == 1);

#if GAIA_OBSERVERS_ENABLED && GAIA_ENABLE_HOOKS
	uint32_t onSetHits = 0;
	wld.observer()
			.event(ecs::ObserverEvent::OnSet) //
			.all<Position>() //
			.on_each([&](ecs::Entity entity, const Position&) {
				CHECK(entity == pairEntity);
				++onSetHits;
			});
#endif
	wld.modify<Position, false>(pairEntity);
	CHECK_FALSE(wld.has<Position>(relation));
#if GAIA_OBSERVERS_ENABLED && GAIA_ENABLE_HOOKS
	CHECK(onSetHits == 0);
	wld.modify<Position, true>(pairEntity);
	CHECK(onSetHits == 1);
#endif
	CHECK(wld.get<Position>(pairEntity).x == doctest::Approx(1.0f));

	const auto position = wld.get<Position>();
	wld.modify<Position, false>(pairEntity, position);
#if GAIA_OBSERVERS_ENABLED && GAIA_ENABLE_HOOKS
	CHECK(onSetHits == 1);
	wld.modify<Position, true>(pairEntity, position);
	CHECK(onSetHits == 2);
#endif

	uint32_t created = 0;
	wld.add_n(pairEntity, 3, [&](ecs::Entity entity) {
		CHECK(wld.has<Position>(entity));
		CHECK_FALSE(entity.pair());
		++created;
	});
	CHECK(created == 3);
}

TEST_CASE("Exact pair records - copy produces ordinary entities") {
	TestWorld twld;

	const auto relation = wld.add();
	const auto target = wld.add();
	const auto source = wld.add();
	const auto parent = wld.add();
	const auto pair = ecs::Pair(relation, target);
	wld.add(source, pair);
	wld.add<Position>(pair, {1.0f, 2.0f, 3.0f});
	wld.add<PositionSparse>(pair, {4.0f, 5.0f, 6.0f});
	wld.child(pair, parent);

	const ecs::Entity pairEntity = pair;
	CHECK(wld.query().all<Position>().count() == 1);

	const auto silentCopy = wld.copy(pair);
	CHECK_FALSE(silentCopy.pair());
	CHECK(silentCopy != pairEntity);
	CHECK(wld.has<Position>(silentCopy));
	CHECK(wld.get<Position>(silentCopy).x == doctest::Approx(1.0f));
	CHECK(wld.has<PositionSparse>(silentCopy));
	CHECK(wld.get<PositionSparse>(silentCopy).x == doctest::Approx(4.0f));
	CHECK(wld.is_child(silentCopy, parent));
	CHECK(wld.has<Position>(pair));
	CHECK(wld.get<Position>(pair).x == doctest::Approx(1.0f));
	CHECK(wld.has<PositionSparse>(pair));
	CHECK(wld.is_child(pair, parent));
	CHECK_FALSE(wld.has<Position>(relation));
	CHECK(wld.query().all<Position>().count() == 2);

	const auto typedCopy = wld.copy(pairEntity);
	CHECK_FALSE(typedCopy.pair());
	CHECK(wld.get<Position>(typedCopy).z == doctest::Approx(3.0f));
	CHECK(wld.is_child(typedCopy, parent));

	uint32_t copied = 0;
	wld.copy_n(pair, 3, [&](ecs::Entity entity) {
		CHECK_FALSE(entity.pair());
		CHECK(wld.has<Position>(entity));
		CHECK(wld.get<Position>(entity).y == doctest::Approx(2.0f));
		CHECK(wld.has<PositionSparse>(entity));
		CHECK(wld.is_child(entity, parent));
		++copied;
	});
	CHECK(copied == 3);

	uint32_t extCopied = 0;
	wld.copy_ext_n(pair, 2, [&](ecs::Entity entity) {
		CHECK_FALSE(entity.pair());
		CHECK(wld.has<Position>(entity));
		CHECK(wld.get<Position>(entity).y == doctest::Approx(2.0f));
		CHECK(wld.has<PositionSparse>(entity));
		CHECK(wld.is_child(entity, parent));
		++extCopied;
	});
	CHECK(extCopied == 2);

#if GAIA_OBSERVERS_ENABLED
	uint32_t addHits = 0;
	wld.observer()
			.event(ecs::ObserverEvent::OnAdd) //
			.all<Position>() //
			.on_each([&](ecs::Entity entity, const Position&) {
				CHECK_FALSE(entity.pair());
				CHECK(entity != pairEntity);
				++addHits;
			});
	const auto observedCopy = wld.copy_ext(pair);
	CHECK_FALSE(observedCopy.pair());
	CHECK(wld.get<Position>(observedCopy).x == doctest::Approx(1.0f));
	CHECK(addHits == 1);
#endif
}

TEST_CASE("Exact pair records - add_n copies type without table values") {
	TestWorld twld;

	const auto relation = wld.add();
	const auto target = wld.add();
	const auto source = wld.add();
	const auto parent = wld.add();
	const auto pair = ecs::Pair(relation, target);
	wld.add(source, pair);
	wld.add<Position>(pair, {1.0f, 2.0f, 3.0f});
	wld.add<PositionSparse>(pair, {4.0f, 5.0f, 6.0f});
	wld.add<AddNDontFragmentValue>(pair, {7.0f});
	wld.child(pair, parent);

	uint32_t created = 0;
	wld.add_n(pair, 3, [&](ecs::Entity entity) {
		CHECK_FALSE(entity.pair());
		CHECK(wld.has<Position>(entity));
		CHECK(wld.has<PositionSparse>(entity));
		CHECK(wld.get<PositionSparse>(entity).x == doctest::Approx(0.0f));
		CHECK(wld.has<AddNDontFragmentValue>(entity));
		CHECK(wld.get<AddNDontFragmentValue>(entity).x == doctest::Approx(7.0f));
		CHECK(wld.is_child(entity, parent));
		++created;
	});
	CHECK(created == 3);
	CHECK(wld.get<Position>(pair).x == doctest::Approx(1.0f));
	CHECK(wld.get<PositionSparse>(pair).x == doctest::Approx(4.0f));
	CHECK_FALSE(wld.has<Position>(relation));
}

TEST_CASE("Exact pair records - instantiate falls back to copy") {
	TestWorld twld;

	const auto relation = wld.add();
	const auto target = wld.add();
	const auto source = wld.add();
	const auto parent = wld.add();
	const auto scene = wld.add();
	const auto pair = ecs::Pair(relation, target);
	wld.add(source, pair);
	wld.add<Position>(pair, {1.0f, 2.0f, 3.0f});
	wld.add<PositionSparse>(pair, {4.0f, 5.0f, 6.0f});
	wld.child(pair, parent);

	const auto instance = wld.instantiate(pair);
	CHECK_FALSE(instance.pair());
	CHECK(wld.get<Position>(instance).x == doctest::Approx(1.0f));
	CHECK(wld.get<PositionSparse>(instance).x == doctest::Approx(4.0f));
	CHECK(wld.is_child(instance, parent));
	CHECK_FALSE(wld.has_direct(instance, ecs::Prefab));

	const auto parented = wld.instantiate(pair, scene);
	CHECK_FALSE(parented.pair());
	CHECK(wld.get<Position>(parented).z == doctest::Approx(3.0f));
	CHECK(wld.is_child(parented, parent));
	CHECK(wld.has_direct(parented, ecs::Pair(ecs::Parent, scene)));

	uint32_t parentedN = 0;
	wld.instantiate_n(pair, scene, 2, [&](ecs::Entity entity) {
		CHECK_FALSE(entity.pair());
		CHECK(wld.get<Position>(entity).z == doctest::Approx(3.0f));
		CHECK(wld.is_child(entity, parent));
		CHECK(wld.has_direct(entity, ecs::Pair(ecs::Parent, scene)));
		++parentedN;
	});
	CHECK(parentedN == 2);

	uint32_t copied = 0;
	wld.instantiate_n(pair, 2, [&](ecs::Entity entity) {
		CHECK_FALSE(entity.pair());
		CHECK(wld.get<Position>(entity).y == doctest::Approx(2.0f));
		CHECK(wld.is_child(entity, parent));
		++copied;
	});
	CHECK(copied == 2);

	const auto spawnedId = wld.size();
	ecs::CommandBufferST cb(wld);
	(void)cb.instantiate(pair);
	cb.commit();
	CHECK(wld.size() == spawnedId + 1);
	const auto spawned = wld.get(spawnedId);
	CHECK_FALSE(spawned.pair());
	CHECK(wld.get<Position>(spawned).x == doctest::Approx(1.0f));
	CHECK(wld.get<PositionSparse>(spawned).x == doctest::Approx(4.0f));
	CHECK(wld.is_child(spawned, parent));
	CHECK_FALSE(wld.has_direct(spawned, ecs::Prefab));
}

TEST_CASE("Exact pair records - instantiate prefab drops Prefab without Is") {
	TestWorld twld;

	const auto relation = wld.add();
	const auto target = wld.add();
	const auto source = wld.add();
	const auto pair = ecs::Pair(relation, target);
	wld.add(source, pair);
	wld.add<Position>(pair, {1.0f, 2.0f, 3.0f});
	wld.add<PositionSparse>(pair, {4.0f, 5.0f, 6.0f});
	wld.add(pair, ecs::Prefab);
	CHECK(wld.has_direct(pair, ecs::Prefab));

	const auto instance = wld.instantiate(pair);
	CHECK_FALSE(instance.pair());
	CHECK(wld.get<Position>(instance).x == doctest::Approx(1.0f));
	CHECK(wld.get<PositionSparse>(instance).x == doctest::Approx(4.0f));
	CHECK_FALSE(wld.has_direct(instance, ecs::Prefab));
	CHECK(wld.find_prefab_instance(instance, pair) == ecs::EntityBad);
	CHECK(wld.sync(pair) == 0);

	uint32_t spawned = 0;
	wld.instantiate_n(pair, 2, [&](ecs::Entity entity) {
		CHECK_FALSE(entity.pair());
		CHECK(wld.get<Position>(entity).x == doctest::Approx(1.0f));
		CHECK_FALSE(wld.has_direct(entity, ecs::Prefab));
		++spawned;
	});
	CHECK(spawned == 2);
}

TEST_CASE("Exact pair records - archetype-based creation") {
	TestWorld twld;

	const auto relation = wld.add();
	const auto target = wld.add();
	const auto source = wld.add();
	const auto pair = ecs::Pair(relation, target);
	wld.add(source, pair);
	wld.add<Position>(pair);

	uint32_t created = 0;
	wld.add_n(pair, 3, [&](ecs::Entity entity) {
		CHECK(wld.has<Position>(entity));
		++created;
	});
	CHECK(created == 3);
}

TEST_CASE("Wildcard pair cleanup - deleting a target shared by many pairs keeps archetype lookup stable") {
	TestWorld twld;

	// Deleting targets of many exact pairs on one source must not use
	// a stale m_entityToArchetypeMap iterator after calc_dst_archetype.
	constexpr uint32_t N = 8;

	const auto trust = wld.add();

	const auto self = wld.add();
	wld.add<Position>(self);

	cnt::darray<ecs::Entity> targets;
	targets.reserve(N);
	GAIA_FOR(N) {
		const auto target = wld.add();
		wld.add<Position>(target);
		wld.add(self, ecs::Pair(trust, target));
		targets.push_back(target);
	}

	for (uint32_t i = 0; i < N; ++i)
		CHECK(wld.has(self, ecs::Pair(trust, targets[i])));

	for (uint32_t i = 0; i < N; ++i)
		wld.del(targets[i]);

	CHECK(wld.has<Position>(self));
	CHECK_FALSE(wld.has(self, ecs::Pair(trust, ecs::All)));

	for (uint32_t i = 0; i < N; ++i) {
		CHECK_FALSE(wld.valid(targets[i]));
		CHECK_FALSE(wld.has(self, ecs::Pair(trust, targets[i])));
	}
}

TEST_CASE("ArchetypeGraph") {
	TestWorld twld;

	const auto rel = wld.add();
	const auto tgt = wld.add();
	const auto ent = wld.add();
	const auto pairEnt = (ecs::Entity)ecs::Pair(rel, tgt);

	wld.name(rel, "Rel");
	wld.name(tgt, "Tgt");
	wld.name(ent, "Entity");

	ecs::ArchetypeGraph graph;
	CHECK(graph.find_edge_right(ent) == ecs::ArchetypeIdHashPairBad);
	CHECK(graph.find_edge_left(pairEnt) == ecs::ArchetypeIdHashPairBad);

	graph.add_edge_right(ent, 17, {101});
	graph.add_edge_left(pairEnt, 23, {202});
	graph.add_edge_right(ent, 17, {101});
	graph.add_edge_left(pairEnt, 23, {202});

	{
		const auto edge = graph.find_edge_right(ent);
		CHECK(edge.id == 17);
		CHECK(edge.hash == ecs::ArchetypeIdHash{101});
	}
	{
		const auto edge = graph.find_edge_left(pairEnt);
		CHECK(edge.id == 23);
		CHECK(edge.hash == ecs::ArchetypeIdHash{202});
	}

	CHECK(graph.right_edges().size() == 1);
	CHECK(graph.left_edges().size() == 1);

	const auto& graphConst = graph;
	CHECK(graphConst.right_edges().size() == 1);
	CHECK(graphConst.left_edges().size() == 1);

	const auto logLevelBackup = util::g_logLevelMask;
	util::g_logLevelMask = 0;
	graphConst.diag(wld);
	util::g_logLevelMask = logLevelBackup;

	graph.del_edge_right(ent);
	graph.del_edge_left(pairEnt);
	CHECK(graph.find_edge_right(ent) == ecs::ArchetypeIdHashPairBad);
	CHECK(graph.find_edge_left(pairEnt) == ecs::ArchetypeIdHashPairBad);
}

TEST_CASE("EntityContainer helpers") {
	ecs::EntityContainerCtx entityCtx{true, false};
	auto entityContainer = ecs::EntityContainer::create(7, 3, &entityCtx);
	CHECK(entityContainer.idx == 7);
	CHECK(entityContainer.data.gen == 3);
	CHECK(entityContainer.data.ent == 1);
	CHECK(entityContainer.data.pair == 0);
	CHECK(entityContainer.data.reserved == 0);
	CHECK(ecs::EntityContainer::handle(entityContainer) == ecs::Entity(7, 3, true, false));
	CHECK(cnt::to_page_storage_id<ecs::EntityContainer>::get(entityContainer) == 7);

	entityContainer.req_del();
	CHECK((entityContainer.flags & ecs::DeleteRequested) != 0);

	ecs::EntityContainers containers;
	const auto entityHandle = containers.entities.alloc(&entityCtx);
	auto& entityRecord = containers.entities[entityHandle.id()];
	entityRecord.row = 11;

	const auto pairHandle = (ecs::Entity)ecs::Pair(ecs::ChildOf, entityHandle);
	ecs::EntityContainerCtx pairCtx{pairHandle.entity(), pairHandle.pair()};
	auto pairRecord = ecs::EntityContainer::create(pairHandle.id(), pairHandle.gen(), &pairCtx);
	pairRecord.row = 22;
	CHECK(containers.pair_record_try_add(pairHandle, GAIA_MOV(pairRecord)));
	CHECK(containers.pair_record_contains(pairHandle));
	const auto* pPairRecord = containers.pair_record_find(pairHandle);
	CHECK(pPairRecord != nullptr);
	if (pPairRecord != nullptr)
		CHECK(pPairRecord->row == 22);

	auto duplicatePairRecord = ecs::EntityContainer::create(pairHandle.id(), pairHandle.gen(), &pairCtx);
	duplicatePairRecord.row = 99;
	CHECK_FALSE(containers.pair_record_try_add(pairHandle, GAIA_MOV(duplicatePairRecord)));
	CHECK(containers[pairHandle].row == 22);

	CHECK(containers[entityHandle].row == 11);
	CHECK(containers[pairHandle].row == 22);

	const auto& containersConst = containers;
	CHECK(containersConst[entityHandle].row == 11);
	CHECK(containersConst[pairHandle].row == 22);

	ecs::EntityContainer removedPairRecord{};
	CHECK(containers.pair_record_remove(pairHandle, removedPairRecord));
	CHECK(removedPairRecord.row == 22);
	CHECK_FALSE(containers.pair_record_contains(pairHandle));
	CHECK_FALSE(containers.pair_record_remove(pairHandle, removedPairRecord));

	pairRecord = ecs::EntityContainer::create(pairHandle.id(), pairHandle.gen(), &pairCtx);
	pairRecord.row = 33;
	CHECK(containers.pair_record_try_add(pairHandle, GAIA_MOV(pairRecord)));
	CHECK(containers[pairHandle].row == 33);

	containers.pair_records_clear();
	CHECK_FALSE(containers.pair_record_contains(pairHandle));
}

TEST_CASE("Component helpers") {
	const ecs::Component denseComp(
			11, 0, (uint32_t)sizeof(Position), (uint32_t)alignof(Position), ecs::DataStorageType::Table);
	const ecs::Component sparseAosComp(
			12, 0, (uint32_t)sizeof(Position), (uint32_t)alignof(Position), ecs::DataStorageType::Sparse);
	const ecs::Component sparseSoaComp(
			13, 2, (uint32_t)sizeof(Position), (uint32_t)alignof(Position), ecs::DataStorageType::Sparse);
	const ecs::Component tagComp(14, 0, 0, 1, ecs::DataStorageType::Table);

	CHECK(ecs::component_uses_table_storage(denseComp));
	CHECK_FALSE(ecs::component_uses_sparse_storage(denseComp));
	CHECK_FALSE(ecs::component_uses_table_storage(sparseAosComp));
	CHECK(ecs::component_uses_sparse_storage(sparseAosComp));
	CHECK(ecs::component_uses_table_storage(sparseSoaComp));
	CHECK_FALSE(ecs::component_uses_sparse_storage(sparseSoaComp));
	CHECK_FALSE(ecs::component_uses_table_storage(tagComp));
	CHECK_FALSE(ecs::component_uses_sparse_storage(tagComp));

	TestWorld twld;
	const auto pos = wld.add<Position>().entity;
	const auto rot = wld.add<Rotation>().entity;
	const auto scl = wld.add<Scale>().entity;

	cnt::sarr<ecs::Entity, 3> comps;
	comps[0] = pos;
	comps[1] = rot;
	comps[2] = scl;

	const auto hashFromSpan = ecs::calc_lookup_hash(ecs::EntitySpan{comps.data(), comps.size()});
	cnt::sarr<uint64_t, 3> compValues;
	compValues[0] = pos.value();
	compValues[1] = rot.value();
	compValues[2] = scl.value();

	const auto hashFromContainer = ecs::calc_lookup_hash(compValues);
	const auto hashContainerExpected =
			ecs::ComponentLookupHash{core::hash_combine(compValues[0], compValues[1], compValues[2])};
	const auto hashSpanExpected = ecs::ComponentLookupHash{core::hash_combine(
			core::calculate_hash64(pos.value()), core::calculate_hash64(rot.value()), core::calculate_hash64(scl.value()))};

	CHECK(hashFromContainer == hashContainerExpected);
	CHECK(hashFromSpan == hashSpanExpected);
	CHECK(ecs::calc_lookup_hash(ecs::EntitySpan{}) == ecs::ComponentLookupHash{0});
	CHECK(ecs::calc_lookup_hash<>() == ecs::ComponentLookupHash{0});
	CHECK(ecs::calc_lookup_hash<Position>() == ecs::ComponentLookupHash{meta::type_info::hash<Position>()});
	CHECK(
			ecs::calc_lookup_hash<Position, Rotation>() ==
			ecs::ComponentLookupHash{
					core::hash_combine(meta::type_info::hash<Position>(), meta::type_info::hash<Rotation>())});

	CHECK(ecs::comp_idx<3>(comps.data(), pos) == 0);
	CHECK(ecs::comp_idx<3>(comps.data(), rot) == 1);
	CHECK(ecs::comp_idx(ecs::EntitySpan{comps.data(), comps.size()}, scl) == 2);
}

TEST_CASE("Chunk::comp_idx with offset") {
	TestWorld twld;
	const auto p = wld.add<Position>().entity;
	const auto r = wld.add<Rotation>().entity;
	const auto s = wld.add<Scale>().entity;
	const auto a = wld.add<Acceleration>().entity;

	// count (1) < cntEntities (4) and count (1) < offset (2, 3)
	const auto eSingle = wld.add();
	wld.build(eSingle).add<Position>().add<Rotation>().add<Scale>().add<Acceleration>().commit();
	const auto* pChunkSingle = wld.fetch(eSingle).pChunk;
	const auto idsSingle = pChunkSingle->ids_view();
	CHECK(idsSingle.size() == 4);
	GAIA_FOR((uint32_t)idsSingle.size()) {
		CHECK(pChunkSingle->comp_idx(idsSingle[i], 0) == i);
		CHECK(pChunkSingle->comp_idx(idsSingle[i], i) == i);
	}
	CHECK(pChunkSingle->comp_idx(p, 0) == pChunkSingle->comp_idx(p));
	CHECK(pChunkSingle->comp_idx(r, 1) == pChunkSingle->comp_idx(r));
	CHECK(pChunkSingle->comp_idx(s, 2) == pChunkSingle->comp_idx(s));
	CHECK(pChunkSingle->comp_idx(a, 3) == pChunkSingle->comp_idx(a));

	// count (16) > cntEntities (2)
	const auto eFirst = wld.add();
	wld.build(eFirst).add<Position>().add<Rotation>().commit();
	GAIA_FOR(15) {
		const auto e = wld.add();
		wld.build(e).add<Position>().add<Rotation>().commit();
	}
	const auto* pChunkMany = wld.fetch(eFirst).pChunk;
	const auto idsMany = pChunkMany->ids_view();
	CHECK(pChunkMany->size() == 16);
	CHECK(idsMany.size() == 2);
	CHECK(pChunkMany->comp_idx(idsMany[1], 1) == 1);
#if !GAIA_ASSERT_ENABLED
	CHECK(pChunkMany->comp_idx(s, 0) == BadIndex);
	CHECK(pChunkMany->comp_idx(idsMany[0], 1) == BadIndex);
#endif
}

#if GAIA_ECS_AUTO_COMPONENT_REGISTRATION
TEST_CASE("Typed APIs - auto component registration is enabled") {
#else
TEST_CASE("Typed APIs - explicit component registration is required") {
#endif
	TestWorld twld;
	auto& cc = wld.comp_cache();

#if GAIA_ECS_AUTO_COMPONENT_REGISTRATION
	CHECK(cc.template find<AutoRegQueryProbe>() == nullptr);
	auto q = wld.query().all<AutoRegQueryProbe>();
	CHECK(cc.template find<AutoRegQueryProbe>() != nullptr);
	CHECK(q.count() == 0);

	CHECK(cc.template find<AutoRegSystemProbe>() == nullptr);
	uint32_t systemHits = 0;
	auto sys = wld.system().all<AutoRegSystemProbe>().on_each([&](const AutoRegSystemProbe&) {
		++systemHits;
	});
	CHECK(cc.template find<AutoRegSystemProbe>() != nullptr);

	CHECK(cc.template find<AutoRegObserverProbe>() == nullptr);
	uint32_t observerHits = 0;
	auto obs = wld.observer().event(ecs::ObserverEvent::OnAdd).all<AutoRegObserverProbe>().on_each([&](ecs::Entity) {
		++observerHits;
	});
	CHECK(cc.template find<AutoRegObserverProbe>() != nullptr);
#else
	const auto& queryComp = wld.add<AutoRegQueryProbe>();
	auto q = wld.query().all<AutoRegQueryProbe>();
	CHECK(cc.template find<AutoRegQueryProbe>() == &queryComp);
	CHECK(q.count() == 0);

	const auto& systemComp = wld.add<AutoRegSystemProbe>();
	uint32_t systemHits = 0;
	auto sys = wld.system().all<AutoRegSystemProbe>().on_each([&](const AutoRegSystemProbe&) {
		++systemHits;
	});
	CHECK(cc.template find<AutoRegSystemProbe>() == &systemComp);

	const auto& observerComp = wld.add<AutoRegObserverProbe>();
	uint32_t observerHits = 0;
	auto obs = wld.observer().event(ecs::ObserverEvent::OnAdd).all<AutoRegObserverProbe>().on_each([&](ecs::Entity) {
		++observerHits;
	});
	CHECK(cc.template find<AutoRegObserverProbe>() == &observerComp);
#endif

	const auto e = wld.add();
	wld.add<AutoRegSystemProbe>(e, {1});
	wld.update();
	CHECK(systemHits == 1);
	(void)sys;

	const auto eObs = wld.add();
	wld.add<AutoRegObserverProbe>(eObs, {1});
	CHECK(observerHits == 1);
	(void)obs;
}

//------------------------------------------------------------------------------
// Hooks
//------------------------------------------------------------------------------

#if GAIA_ENABLE_HOOKS

static thread_local uint32_t hook_trigger_cnt = 0;

TEST_CASE("Hooks") {
	#if GAIA_ENABLE_ADD_DEL_HOOKS
	SUBCASE("add") {
		TestWorld twld;
		const auto& pitem = wld.add<Position>();
		hook_trigger_cnt = 0;

		auto e = wld.add();
		wld.add<Position>(e);
		CHECK(hook_trigger_cnt == 0);
		wld.add<Rotation>(e);
		CHECK(hook_trigger_cnt == 0);

		// Set up a hook for adding a Position component
		// ecs::ComponentCache::hooks(pitem).func_add = position_hook;
		ecs::ComponentCache::hooks(pitem).func_add = //
				[](const ecs::World& w, const ecs::ComponentCacheItem& cci, ecs::Entity src) {
					(void)w;
					(void)cci;
					(void)src;
					++hook_trigger_cnt;
				};

		// Components were added already so we don't expect the hook to trigger yet
		wld.add<Position>(e);
		CHECK(hook_trigger_cnt == 0);
		wld.add<Rotation>(e);
		CHECK(hook_trigger_cnt == 0);

		// The component has been removed, and added again. Triggering the hook is expected
		wld.del<Position>(e);
		wld.add<Position>(e);
		CHECK(hook_trigger_cnt == 1);

		// No trigger on Rotation expected because no such trigger has been registered
		wld.del<Rotation>(e);
		wld.add<Rotation>(e);
		CHECK(hook_trigger_cnt == 1);

		// Trigger for new additions
		wld.add<Position>(wld.add());
		wld.add<Position>(wld.add());
		CHECK(hook_trigger_cnt == 3);
	}

	SUBCASE("copy add") {
		using PairType = ecs::pair<ErasedPairRelationTag, ErasedPairPayload>;

		TestWorld twld;
		const auto& positionItem = wld.add<Position>();
		const auto& sparseItem = wld.add<PositionSparse>();
		(void)wld.add<ErasedPairRelationTag>();
		const auto& pairPayloadItem = wld.add<ErasedPairPayload>();
		hook_trigger_cnt = 0;

		auto countAdd = [](const ecs::World&, const ecs::ComponentCacheItem&, ecs::Entity) {
			++hook_trigger_cnt;
		};
		ecs::ComponentCache::hooks(positionItem).func_add = countAdd;
		ecs::ComponentCache::hooks(sparseItem).func_add = countAdd;
		ecs::ComponentCache::hooks(pairPayloadItem).func_add = countAdd;

		const auto source = wld.add();
		wld.add<Position>(source, {1.0f, 2.0f, 3.0f});
		wld.add<PositionSparse>(source, {4.0f, 5.0f, 6.0f});
		wld.add<PairType>(source, {7.0f, 8.0f});
		CHECK(hook_trigger_cnt == 3);
		hook_trigger_cnt = 0;

		(void)wld.copy(source);
		CHECK(hook_trigger_cnt == 3);
		(void)wld.copy_ext(source);
		CHECK(hook_trigger_cnt == 6);
		wld.copy_n(source, 3);
		CHECK(hook_trigger_cnt == 15);
		wld.copy_ext_n(source, 4);
		CHECK(hook_trigger_cnt == 27);

		const auto parent = wld.add();
		wld.instantiate_n(source, parent, 2);
		CHECK(hook_trigger_cnt == 33);
	}

	SUBCASE("prefab pair add") {
		using PairType = ecs::pair<ErasedPairRelationTag, ErasedPairPayload>;

		TestWorld twld;
		const auto& relationItem = wld.add<ErasedPairRelationTag>();
		const auto& pairPayloadItem = wld.add<ErasedPairPayload>();
		hook_trigger_cnt = 0;
		ecs::ComponentCache::hooks(pairPayloadItem).func_add = //
				[](const ecs::World&, const ecs::ComponentCacheItem&, ecs::Entity) {
					++hook_trigger_cnt;
				};

		const auto prefab = wld.prefab();
		wld.add<PairType>(prefab, {7.0f, 8.0f});
		CHECK(hook_trigger_cnt == 1);
		hook_trigger_cnt = 0;

		const auto instance = wld.instantiate(prefab);
		CHECK(hook_trigger_cnt == 1);
		const auto& payload = wld.get<PairType>(instance);
		CHECK(payload.x == doctest::Approx(7.0f));
		CHECK(payload.y == doctest::Approx(8.0f));

		wld.instantiate_n(prefab, 3);
		CHECK(hook_trigger_cnt == 4);

		const auto syncPrefab = wld.prefab();
		const auto syncInstance = wld.instantiate(syncPrefab);
		wld.add<PairType>(syncPrefab, {9.0f, 10.0f});
		hook_trigger_cnt = 0;
		CHECK(wld.sync(syncPrefab) == 1);
		CHECK(hook_trigger_cnt == 1);
		const auto& syncPayload = wld.get<PairType>(syncInstance);
		CHECK(syncPayload.x == doctest::Approx(9.0f));
		CHECK(syncPayload.y == doctest::Approx(10.0f));

		const auto pair = ecs::Pair(relationItem.entity, pairPayloadItem.entity);
		const auto base = wld.add();
		const auto derived = wld.add();
		wld.add<PairType>(base, {11.0f, 12.0f});
		wld.add(pair, ecs::Pair(ecs::OnInstantiate, ecs::Inherit));
		wld.as(derived, base);
		hook_trigger_cnt = 0;
		CHECK(wld.override(derived, pair));
		CHECK(hook_trigger_cnt == 1);
		const auto& overridePayload = wld.get<PairType>(derived);
		CHECK(overridePayload.x == doctest::Approx(11.0f));
		CHECK(overridePayload.y == doctest::Approx(12.0f));
	}

	SUBCASE("del") {
		TestWorld twld;
		const auto& pitem = wld.add<Position>();
		hook_trigger_cnt = 0;

		auto e = wld.add();

		// Set up a hook for deleting a Position component
		ecs::ComponentCache::hooks(pitem).func_del = //
				[](const ecs::World& w, const ecs::ComponentCacheItem& cci, ecs::Entity src) {
					(void)w;
					(void)cci;
					(void)src;
					++hook_trigger_cnt;
				};

		#if !GAIA_ASSERT_ENABLED
		// No components were added yet so we don't expect the hook to trigger
		wld.del<Position>(e);
		CHECK(hook_trigger_cnt == 0);
		wld.del<Rotation>(e);
		CHECK(hook_trigger_cnt == 0);
		#endif

		// The component has been added. No triggering yet
		wld.add<Rotation>(e);
		wld.add<Position>(e);
		CHECK(hook_trigger_cnt == 0);

		// Don't trigger for components without a hook
		wld.del<Rotation>(e);
		CHECK(hook_trigger_cnt == 0);

		// Trigger now
		wld.del<Position>(e);
		CHECK(hook_trigger_cnt == 1);

		#if !GAIA_ASSERT_ENABLED
		// Don't trigger again
		wld.del<Position>(e);
		CHECK(hook_trigger_cnt == 1);
		#endif

		// Component added and removed. Trigger again.
		wld.add<Position>(e);
		wld.del<Position>(e);
		CHECK(hook_trigger_cnt == 2);

		// Deleting an entity also removes each owned component and must run its delete hook.
		auto entityToDelete = wld.add();
		wld.add<Position>(entityToDelete);
		wld.del(entityToDelete);
		CHECK(hook_trigger_cnt == 3);
		wld.update();
		CHECK(hook_trigger_cnt == 3);

		// Cascaded entity deletion must use the same component delete hook path.
		const auto relation = wld.add();
		const auto target = wld.add();
		wld.add(relation, ecs::Pair(ecs::OnDeleteTarget, ecs::Delete));
		const auto cascadeSource = wld.add();
		wld.add<Position>(cascadeSource);
		wld.add(cascadeSource, ecs::Pair(relation, target));
		wld.del(target);
		CHECK(hook_trigger_cnt == 4);
		wld.update();
		CHECK(hook_trigger_cnt == 4);

		#if !GAIA_ASSERT_ENABLED
		// Don't trigger again
		wld.del<Position>(e);
		CHECK(hook_trigger_cnt == 4);
		#endif
	}
	#endif

	#if GAIA_ENABLE_SET_HOOKS
	SUBCASE("set") {
		TestWorld twld;
		const auto& pitem = wld.add<Position>();
		hook_trigger_cnt = 0;

		auto e = wld.add();
		wld.add<Position>(e);
		CHECK(hook_trigger_cnt == 0);
		wld.add<Rotation>(e);
		CHECK(hook_trigger_cnt == 0);

		// Set up a hook for setting a Position component
		ecs::ComponentCache::hooks(pitem).func_set = //
				[](const ecs::World& w, const ecs::ComponentRecord& rec, ecs::Chunk& chunk) {
					(void)w;
					(void)rec;
					(void)chunk;
					++hook_trigger_cnt;
				};

		// Adding shouldn't trigger the set trigger
		{
			hook_trigger_cnt = 0;
			wld.add<Position>(e);
			CHECK(hook_trigger_cnt == 0);
			wld.add<Rotation>(e);
			CHECK(hook_trigger_cnt == 0);

			wld.del<Position>(e);
			wld.add<Position>(e);
			CHECK(hook_trigger_cnt == 0);

			wld.del<Rotation>(e);
			wld.add<Rotation>(e);
			CHECK(hook_trigger_cnt == 0);
		}

		// Don't trigger when setting a different component
		{
			hook_trigger_cnt = 0;
			wld.set<Rotation>(e) = {};
			CHECK(hook_trigger_cnt == 0);
			(void)wld.acc(e).get<Rotation>();
			CHECK(hook_trigger_cnt == 0);
			(void)wld.acc_mut(e).get<Rotation>();
			CHECK(hook_trigger_cnt == 0);
			wld.acc_mut(e).set<Rotation>({});
			CHECK(hook_trigger_cnt == 0);
			wld.acc_mut(e).sset<Rotation>({});
			CHECK(hook_trigger_cnt == 0);
			// Modify + no hooks doesn't trigger
			wld.modify<Rotation, false>(e);
			CHECK(hook_trigger_cnt == 0);
			// Modify + hooks would trigger but we don't have any trigger set for Rotation
			wld.modify<Rotation, true>(e);
			CHECK(hook_trigger_cnt == 0);
		}

		// Trigger for mutable access
		{
			hook_trigger_cnt = 0;
			wld.set<Position>(e) = {};
			CHECK(hook_trigger_cnt == 1);
			(void)wld.acc(e).get<Position>();
			CHECK(hook_trigger_cnt == 1);
			(void)wld.acc_mut(e).get<Position>();
			CHECK(hook_trigger_cnt == 1);
			wld.acc_mut(e).set<Position>({});
			CHECK(hook_trigger_cnt == 2);
			// Silent set doesn't trigger
			wld.acc_mut(e).sset<Position>({});
			CHECK(hook_trigger_cnt == 2);
			// Modify + no hooks doesn't trigger
			wld.modify<Position, false>(e);
			CHECK(hook_trigger_cnt == 2);
			// Modify + hooks does trigger
			wld.modify<Position, true>(e);
			CHECK(hook_trigger_cnt == 3);
		}
	}
	#endif
}

#endif

//------------------------------------------------------------------------------
// Multiple worlds
//------------------------------------------------------------------------------

TEST_CASE("Multiple worlds") {
	ecs::World w1, w2;
	{
		auto e = w1.add();
		w1.add<Position>(e, {1, 1, 1});
		(void)w1.copy(e);
		(void)w1.copy(e);
	}
	{
		auto e = w2.add();
		w2.add<Scale>(e, {2, 0, 0});
		w2.add<Position>(e, {2, 2, 2});
	}

	uint32_t c = 0;
	auto q1 = w1.query().all<Position>();
	q1.each([&c](const Position& p) {
		CHECK(p.x == 1.f);
		CHECK(p.y == 1.f);
		CHECK(p.z == 1.f);
		++c;
	});
	CHECK(c == 3);

	c = 0;
	auto q2 = w2.query().all<Position>();
	q2.each([&c](const Position& p) {
		CHECK(p.x == 2.f);
		CHECK(p.y == 2.f);
		CHECK(p.z == 2.f);
		++c;
	});
	CHECK(c == 1);
}

TEST_CASE("CommandBuffer - instantiate grouping and single-lock instantiate_n handle mixed groups and cancellations") {
	TestWorld twld;

	const auto prefabA = wld.prefab();
	wld.add<Position>(prefabA, {1.0f, 2.0f, 3.0f});
	const auto prefabB = wld.prefab();
	wld.add<Position>(prefabB, {4.0f, 5.0f, 6.0f});
	const auto parent1 = wld.add();
	const auto parent2 = wld.add();

	// Interleaved instantiate groups + canceled temporary in ST optimizing buffer.
	{
		ecs::CommandBufferST cb(wld);
		const auto tA1 = cb.instantiate(prefabA, parent1);
		const auto tB1 = cb.instantiate(prefabB, parent2);
		const auto tACanceled = cb.instantiate(prefabA, parent1);
		const auto tA2 = cb.instantiate(prefabA, parent1);
		cb.set<Position>(tA1, {10.0f, 2.0f, 3.0f});
		cb.set<Position>(tB1, {40.0f, 5.0f, 6.0f});
		cb.del(tACanceled);
		cb.set<Position>(tA2, {20.0f, 2.0f, 3.0f});
		cb.commit();

		CHECK(wld.query().all<Position>().all(ecs::Pair(ecs::Parent, parent1)).count() == 2U);
		CHECK(wld.query().all<Position>().all(ecs::Pair(ecs::Parent, parent2)).count() == 1U);
	}

	// Single-lock no-callback instantiate_n overloads on MT command buffer (including count == 0).
	{
		ecs::CommandBufferMT cb(wld);
		cb.instantiate_n(prefabA, 0U);
		cb.instantiate_n(prefabA, parent1, 0U);
		cb.instantiate_n(prefabA, 5U);
		cb.instantiate_n(prefabB, parent2, 3U);
		cb.commit();

		CHECK(wld.query().all<Position>().all(ecs::Pair(ecs::Is, prefabA)).count() == 7U);
		CHECK(wld.query().all<Position>().all(ecs::Pair(ecs::Parent, parent2)).count() == 4U);
	}
}
