#include "test_common.h"
#include <thread>

namespace {
	struct CmdBufRelPayload {
		float x;
		float y;
	};
	struct CmdBufRelTarget {};
	using CmdBufRelPair = ecs::pair<CmdBufRelPayload, CmdBufRelTarget>;

	struct CmdBufCtorTag {
		inline static uint32_t constructed = 0;
		CmdBufCtorTag() {
			++constructed;
		}
	};

	//! Counts sparse-store initialization during table archetype transitions.
	struct SparseCtorProbe {
		GAIA_STORAGE(Sparse);
		inline static uint32_t ctorCalls = 0;
		uint32_t value;

		SparseCtorProbe(): value(17) {
			++ctorCalls;
		}
	};

	struct CmdBufPartialPayload {
		int serialized = 0;
		int omitted = 7;

		template <typename Serializer>
		void save(Serializer& serializer) const {
			serializer.save(serialized);
		}
		template <typename Serializer>
		void load(Serializer& serializer) {
			serializer.load(serialized);
		}
	};
} // namespace

TEST_CASE("CommandBuffer") {
	SUBCASE("Entity creation") {
		TestWorld twld;
		ecs::CommandBufferST cb(wld);

		const uint32_t N = 100;
		GAIA_FOR(N) {
			[[maybe_unused]] auto tmp = cb.add();
		}

		cb.commit();

		CHECK(wld.size() == ecs::GAIA_ID(LastCoreComponent).id() + 1 + N);
	}

	SUBCASE("Entity creation from a query") {
		TestWorld twld;
		auto mainEntity = wld.add();
		wld.add<Position>(mainEntity, {1, 2, 3});

		uint32_t cnt = 0;
		auto q = wld.query().all<Position>();
		q.each([&](ecs::Iter& it) {
			auto& cb = it.cmd_buffer_st();
			auto e = cb.add();
			cb.add<Position>(e, {4, 5, 6});
			++cnt;
		});
		CHECK(cnt == 1);

		cnt = 0;
		q.each([&](ecs::Iter& it) {
			auto ev = it.view<ecs::Entity>();
			auto pv = it.view<Position>();
			GAIA_EACH(it) {
				const auto& p = pv[i];
				if (ev[i] == mainEntity) {
					CHECK(p.x == 1.f);
					CHECK(p.y == 2.f);
					CHECK(p.z == 3.f);
				} else {
					CHECK(p.x == 4.f);
					CHECK(p.y == 5.f);
					CHECK(p.z == 6.f);
				}
				++cnt;
			}
		});
		CHECK(cnt == 2);
	}

	SUBCASE("Adding a component to matched entities from a retained query") {
		TestWorld twld;

		auto e1 = wld.add();
		wld.add<Position>(e1, {1, 2, 3});
		auto e2 = wld.add();
		wld.add<Position>(e2, {4, 5, 6});
		(void)wld.add<Rotation>();

		auto q = wld.query().all<Position>();
		uint32_t queued = 0;
		q.each([&](ecs::Iter& it) {
			auto ev = it.view<ecs::Entity>();
			auto& cb = it.cmd_buffer_st();
			GAIA_EACH(it) {
				cb.add<Rotation>(ev[i], {1, 0, 0, 1});
				++queued;
			}
		});

		CHECK(queued == 2);
		CHECK(wld.has<Rotation>(e1));
		CHECK(wld.has<Rotation>(e2));
		CHECK(q.count() == 2);
		CHECK(wld.query().all<Position>().all<Rotation>().count() == 2);
	}

	SUBCASE("Entity creation from another entity") {
		TestWorld twld;
		ecs::CommandBufferST cb(wld);

		auto mainEntity = wld.add();

		const uint32_t N = 100;
		GAIA_FOR(N) {
			[[maybe_unused]] auto tmp = cb.copy(mainEntity);
		}

		cb.commit();

		CHECK(wld.size() == ecs::GAIA_ID(LastCoreComponent).id() + 1 + 1 + N); // core + mainEntity + N others
	}

	SUBCASE("Entity creation from a to-be-created entity") {
		TestWorld twld;
		ecs::CommandBufferST cb(wld);

		auto mainEntity = cb.add();

		const uint32_t N = 100;
		GAIA_FOR(N) {
			[[maybe_unused]] auto tmp = cb.copy(mainEntity);
		}

		cb.commit();

		CHECK(wld.size() == ecs::GAIA_ID(LastCoreComponent).id() + 1 + 1 + N); // core + mainEntity + N others
	}

	SUBCASE("Entity creation from another entity with a component") {
		{
			TestWorld twld;
			ecs::CommandBufferST cb(wld);
			auto mainEntity = wld.add();

			wld.add<Position>(mainEntity, {1, 2, 3});

			auto q = wld.query().all<Position>();
			CHECK(q.count() == 1);
			uint32_t i = 0;
			q.each([&](const Position& p) {
				CHECK(p.x == 1.f);
				CHECK(p.y == 2.f);
				CHECK(p.z == 3.f);
				++i;
			});
			CHECK(i == 1);

			(void)wld.copy(mainEntity);
			CHECK(q.count() == 2);
			i = 0;
			q.each([&](const Position& p) {
				CHECK(p.x == 1.f);
				CHECK(p.y == 2.f);
				CHECK(p.z == 3.f);
				++i;
			});
			CHECK(i == 2);
		}

		{
			TestWorld twld;
			ecs::CommandBufferST cb(wld);
			auto mainEntity = wld.add();

			wld.add<Position>(mainEntity, {1, 2, 3});

			[[maybe_unused]] auto tmp = cb.copy(mainEntity);
			cb.commit();

			auto q = wld.query().all<Position>();
			CHECK(q.count() == 2);
			uint32_t i = 0;
			q.each([&](const Position& p) {
				CHECK(p.x == 1.f);
				CHECK(p.y == 2.f);
				CHECK(p.z == 3.f);
				++i;
			});
			CHECK(i == 2);
		}
	}

	SUBCASE("Entity creation from another entity with a SoA component") {
		{
			TestWorld twld;
			ecs::CommandBufferST cb(wld);
			auto mainEntity = wld.add();

			wld.add<PositionSoA>(mainEntity, {1, 2, 3});

			auto q = wld.query().all<PositionSoA>();
			CHECK(q.count() == 1);
			uint32_t i = 0;
			q.each([&](const PositionSoA& p) {
				CHECK(p.x == 1.f);
				CHECK(p.y == 2.f);
				CHECK(p.z == 3.f);
				++i;
			});
			CHECK(i == 1);

			(void)wld.copy(mainEntity);
			CHECK(q.count() == 2);
			i = 0;
			q.each([&](const PositionSoA& p) {
				CHECK(p.x == 1.f);
				CHECK(p.y == 2.f);
				CHECK(p.z == 3.f);
				++i;
			});
			CHECK(i == 2);
		}

		{
			TestWorld twld;
			ecs::CommandBufferST cb(wld);
			auto mainEntity = wld.add();

			wld.add<PositionSoA>(mainEntity, {1, 2, 3});

			(void)cb.copy(mainEntity);
			cb.commit();

			auto q = wld.query().all<PositionSoA>();
			CHECK(q.count() == 2);
			uint32_t i = 0;
			q.each([&](const PositionSoA& p) {
				CHECK(p.x == 1.f);
				CHECK(p.y == 2.f);
				CHECK(p.z == 3.f);
				++i;
			});
			CHECK(i == 2);
		}
	}

	SUBCASE("Delayed component addition to an existing entity") {
		TestWorld twld;
		ecs::CommandBufferST cb(wld);

		auto e = wld.add();
		cb.add<Position>(e);
		CHECK_FALSE(wld.has<Position>(e));
		cb.commit();
		CHECK(wld.has<Position>(e));
	}

	SUBCASE("Delayed component addition (via entity) to an existing entity") {
		TestWorld twld;
		ecs::CommandBufferST cb(wld);

		auto p = wld.add<Position>().entity;

		auto e = wld.add();
		cb.add(e, p);
		CHECK_FALSE(wld.has(e, p));
		cb.commit();
		CHECK(wld.has(e, p));
	}

	SUBCASE("Delayed relation pair addition and removal") {
		TestWorld twld;
		ecs::CommandBufferST cb(wld);

		auto rel = wld.add();
		auto tgt = wld.add();
		auto e = wld.add();
		ecs::Pair pair(rel, tgt);

		cb.add(e, pair);
		CHECK_FALSE(wld.has(e, pair));
		cb.commit();
		CHECK(wld.has(e, pair));

		cb.del(e, pair);
		CHECK(wld.has(e, pair));
		cb.commit();
		CHECK_FALSE(wld.has(e, pair));

		cb.add(e, static_cast<ecs::Entity>(pair));
		CHECK_FALSE(wld.has(e, pair));
		cb.commit();
		CHECK(wld.has(e, pair));

		cb.del(e, static_cast<ecs::Entity>(pair));
		CHECK(wld.has(e, pair));
		cb.commit();
		CHECK_FALSE(wld.has(e, pair));
	}

	SUBCASE("Delayed relationship payload add and set") {
		TestWorld twld;
		(void)wld.add<CmdBufRelPair::rel>();
		(void)wld.add<CmdBufRelPair::tgt>();
		const auto relation = wld.add<CmdBufRelPair::rel>().entity;
		const auto target = wld.add<CmdBufRelPair::tgt>().entity;
		const auto pair = ecs::Pair(relation, target);
		const auto source = wld.add();
		const auto other = wld.add();

		wld.add(source, pair, CmdBufRelPayload{1.0f, 2.0f});
		CHECK(wld.get<CmdBufRelPair>(source).x == doctest::Approx(1.0f));
		CHECK(wld.get<CmdBufRelPair>(source).y == doctest::Approx(2.0f));
		CHECK_FALSE(wld.has<CmdBufRelPayload>(relation));

		ecs::CommandBufferST cb(wld);
		cb.add(other, pair, CmdBufRelPayload{3.0f, 4.0f});
		CHECK_FALSE(wld.has(other, pair));
		cb.commit();
		CHECK(wld.get<CmdBufRelPair>(other).x == doctest::Approx(3.0f));
		CHECK(wld.get<CmdBufRelPair>(other).y == doctest::Approx(4.0f));
		CHECK_FALSE(wld.has<CmdBufRelPayload>(relation));

		const ecs::Entity pairEntity = pair;
		const auto packed = wld.add();
		cb.add(packed, pairEntity, CmdBufRelPayload{5.0f, 6.0f});
		cb.commit();
		CHECK(wld.get<CmdBufRelPair>(packed).x == doctest::Approx(5.0f));

		cb.set(other, pair, CmdBufRelPayload{7.0f, 8.0f});
		cb.commit();
		CHECK(wld.get<CmdBufRelPair>(other).x == doctest::Approx(7.0f));
		CHECK(wld.get<CmdBufRelPair>(other).y == doctest::Approx(8.0f));

		const auto reduced = wld.add();
		cb.add(reduced, pair, CmdBufRelPayload{9.0f, 10.0f});
		cb.set(reduced, pair, CmdBufRelPayload{11.0f, 12.0f});
		cb.commit();
		CHECK(wld.get<CmdBufRelPair>(reduced).x == doctest::Approx(11.0f));
		CHECK(wld.get<CmdBufRelPair>(reduced).y == doctest::Approx(12.0f));
	}

	SUBCASE("Delayed pair addition with temporary relation and target") {
		TestWorld twld;
		ecs::CommandBufferST cb(wld);

		const auto source = wld.add();
		const auto firstDeferredId = wld.size();
		const auto relationTmp = cb.add();
		const auto targetTmp = cb.add();
		cb.add(source, ecs::Pair(relationTmp, targetTmp));
		cb.commit();

		const auto relation = wld.get(firstDeferredId);
		const auto target = wld.get(firstDeferredId + 1);
		CHECK(wld.has(source, ecs::Pair(relation, target)));
	}

	SUBCASE("Delayed exact pair addition followed by wildcard removal") {
		TestWorld twld;
		ecs::CommandBufferST cb(wld);

		const auto relation = wld.add();
		const auto target = wld.add();
		const auto source = wld.add();
		wld.add(relation, ecs::Exclusive);
		wld.add(relation, ecs::DontFragment);

		cb.add(source, ecs::Pair(relation, target));
		cb.del(source, ecs::Pair(relation, ecs::All));
		cb.commit();

		CHECK_FALSE(wld.has(source, ecs::Pair(relation, ecs::All)));

		cb.del(source, ecs::Pair(relation, ecs::All));
		cb.add(source, ecs::Pair(relation, target));
		cb.commit();

		CHECK(wld.has(source, ecs::Pair(relation, target)));
	}

	SUBCASE("Delayed exclusive pair additions preserve target order") {
		TestWorld twld;
		ecs::CommandBufferST cb(wld);

		const auto relation = wld.add();
		const auto targetA = wld.add();
		const auto targetB = wld.add();
		const auto source = wld.add();
		wld.add(relation, ecs::Exclusive);
		wld.add(relation, ecs::DontFragment);

		cb.add(source, ecs::Pair(relation, targetB));
		cb.add(source, ecs::Pair(relation, targetA));
		cb.commit();

		CHECK(wld.target(source, relation) == targetA);
	}

	SUBCASE("Delayed entity addition to an existing entity") {
		TestWorld twld;
		ecs::CommandBufferST cb(wld);

		auto e = wld.add(); // core + 1
		const auto s = wld.size();
		auto tmp = cb.add();
		CHECK(wld.size() == s); // no new added entity
		cb.add(e, tmp);
		cb.commit();
		CHECK(wld.size() == s + 1); // new entity added

		auto e2 = wld.get(s); // core + e + new entity
		CHECK(wld.has(e, e2));
	}

	SUBCASE("Delayed component addition to a to-be-created entity") {
		TestWorld twld;
		ecs::CommandBufferST cb(wld);

		(void)wld.add<Position>();

		const auto s = wld.size();

		auto tmp = cb.add(); // no new entity created yet
		CHECK(wld.size() == s);
		cb.add<Position>(tmp); // component entity created
		CHECK(wld.size() == s);
		cb.commit();
		CHECK(wld.size() == s + 1);

		auto e = wld.get(s); // + new entity
		CHECK(wld.has<Position>(e));
	}

	SUBCASE("Delayed component addition (via entity) to a to-be-created entity") {
		TestWorld twld;
		ecs::CommandBufferST cb(wld);

		(void)wld.add<Position>();

		const auto s = wld.size();
		auto p = wld.add<Position>().entity;
		CHECK(wld.size() == s);

		auto tmp = cb.add(); // no new entity created yet
		CHECK(wld.size() == s);
		cb.add(tmp, p);
		CHECK(wld.size() == s);
		cb.commit();
		CHECK(wld.size() == s + 1);

		auto e = wld.get(s); // + new entity
		CHECK(wld.has(e, p));
	}

	SUBCASE("Delayed entity addition to a to-be-created entity") {
		TestWorld twld;
		ecs::CommandBufferST cb(wld);

		const auto s = wld.size();
		auto tmpA = cb.add();
		auto tmpB = cb.add(); // core + 0 (no new entity created yet)
		CHECK(wld.size() == s);
		cb.add(tmpA, tmpB);
		CHECK(wld.size() == s);
		cb.commit();
		CHECK(wld.size() == s + 2);

		auto e1 = wld.get(s);
		auto e2 = wld.get(s + 1);
		CHECK(wld.has(e1, e2));
	}

	SUBCASE("Delayed component setting of an existing entity") {
		TestWorld twld;
		ecs::CommandBufferST cb(wld);

		auto e = wld.add();

		cb.add<Position>(e);
		cb.set<Position>(e, {1, 2, 3});
		CHECK_FALSE(wld.has<Position>(e));

		cb.commit();
		CHECK(wld.has<Position>(e));

		auto p = wld.get<Position>(e);
		CHECK(p.x == 1);
		CHECK(p.y == 2);
		CHECK(p.z == 3);
	}

	SUBCASE("Interleaved add and set initialize before OnAdd") {
		TestWorld twld;
		ecs::CommandBufferST cb(wld);

		const auto entity = wld.add();
		uint32_t addHits = 0;
		Position observed{};
		(void)wld.observer()
				.event(ecs::ObserverEvent::OnAdd)
				.all<Position>()
				.on_each([&](const Position& value) {
					++addHits;
					observed = value;
				})
				.entity();

		cb.add<Position>(entity);
		cb.add<Acceleration>(entity);
		cb.set<Position>(entity, {1, 2, 3});
		cb.commit();

		CHECK(addHits == 1);
		CHECK(observed.x == 1);
		CHECK(observed.y == 2);
		CHECK(observed.z == 3);
	}

	SUBCASE("Delayed 2 components setting of an existing entity") {
		TestWorld twld;
		ecs::CommandBufferST cb(wld);

		auto e = wld.add();

		cb.add<Position>(e);
		cb.set<Position>(e, {1, 2, 3});
		cb.add<Acceleration>(e);
		cb.set<Acceleration>(e, {4, 5, 6});
		CHECK_FALSE(wld.has<Position>(e));
		CHECK_FALSE(wld.has<Acceleration>(e));

		cb.commit();
		CHECK(wld.has<Position>(e));
		CHECK(wld.has<Acceleration>(e));

		auto p = wld.get<Position>(e);
		CHECK(p.x == 1.f);
		CHECK(p.y == 2.f);
		CHECK(p.z == 3.f);

		auto a = wld.get<Acceleration>(e);
		CHECK(a.x == 4.f);
		CHECK(a.y == 5.f);
		CHECK(a.z == 6.f);
	}

	SUBCASE("Delayed component setting of a to-be-created entity") {
		TestWorld twld;
		ecs::CommandBufferST cb(wld);

		(void)wld.add<Position>();

		const auto s = wld.size();
		auto tmp = cb.add();
		CHECK(wld.size() == s);

		cb.add<Position>(tmp);
		CHECK(wld.size() == s);
		cb.set<Position>(tmp, {1, 2, 3});
		cb.commit();
		CHECK(wld.size() == s + 1); // + new entity

		auto e = wld.get(s);
		CHECK(wld.has<Position>(e));

		auto p = wld.get<Position>(e);
		CHECK(p.x == 1.f);
		CHECK(p.y == 2.f);
		CHECK(p.z == 3.f);
	}

	SUBCASE("Delayed component add+delete of a temporary entity") {
		TestWorld twld;
		ecs::CommandBufferST cb(wld);

		(void)wld.add<Position>();

		const auto s = wld.size();
		auto tmp = cb.add();
		CHECK(wld.size() == s);

		cb.add<Position>(tmp);
		CHECK(wld.size() == s);
		cb.del<Position>(tmp);
		cb.commit();
		CHECK(wld.size() == s + 1); // + new entity

		auto e = wld.get(s);
		CHECK_FALSE(wld.has<Position>(e));
	}

	SUBCASE("Delayed component add+set+set") {
		TestWorld twld;
		ecs::CommandBufferST cb(wld);

		(void)wld.add<Position>();

		const auto s = wld.size();
		auto tmp = cb.add();
		CHECK(wld.size() == s);

		cb.add<Position>(tmp);
		cb.set<Position>(tmp, {1, 2, 3});
		CHECK(wld.size() == s);
		cb.set<Position>(tmp, {4, 5, 6});
		cb.commit();
		CHECK(wld.size() == s + 1); // + new entity

		auto e = wld.get(s);
		CHECK(wld.has<Position>(e));

		auto p = wld.get<Position>(e);
		CHECK(p.x == 4.f);
		CHECK(p.y == 5.f);
		CHECK(p.z == 6.f);
	}

	SUBCASE("Delayed component add+set+set+del") {
		TestWorld twld;
		ecs::CommandBufferST cb(wld);

		(void)wld.add<Position>();

		const auto s = wld.size();
		auto tmp = cb.add();
		CHECK(wld.size() == s);

		cb.add<Position>(tmp);
		cb.set<Position>(tmp, {1, 2, 3});
		CHECK(wld.size() == s);
		cb.set<Position>(tmp, {4, 5, 6});
		cb.del(tmp);
		cb.commit();
		CHECK(wld.size() == s);
	}

	SUBCASE("Delayed 2 components setting of a to-be-created entity") {
		TestWorld twld;
		ecs::CommandBufferST cb(wld);

		(void)wld.add<Position>();
		(void)wld.add<Acceleration>();

		const auto s = wld.size();
		auto tmp = cb.add();
		CHECK(wld.size() == s);

		cb.add<Position>(tmp);
		cb.add<Acceleration>(tmp);
		cb.set<Position>(tmp, {1, 2, 3});
		cb.set<Acceleration>(tmp, {4, 5, 6});
		cb.commit();
		CHECK(wld.size() == s + 1); // + new entity

		auto e = wld.get(s);
		CHECK(wld.has<Position>(e));
		CHECK(wld.has<Acceleration>(e));

		auto p = wld.get<Position>(e);
		CHECK(p.x == 1.f);
		CHECK(p.y == 2.f);
		CHECK(p.z == 3.f);

		auto a = wld.get<Acceleration>(e);
		CHECK(a.x == 4.f);
		CHECK(a.y == 5.f);
		CHECK(a.z == 6.f);
	}

	SUBCASE("Delayed component add with setting of a to-be-created entity") {
		TestWorld twld;
		ecs::CommandBufferST cb(wld);

		(void)wld.add<Position>();

		const auto s = wld.size();
		auto tmp = cb.add();
		CHECK(wld.size() == s);

		cb.add<Position>(tmp, {1, 2, 3});
		cb.commit();
		CHECK(wld.size() == s + 1); // + new entity

		auto e = wld.get(s);
		CHECK(wld.has<Position>(e));

		auto p = wld.get<Position>(e);
		CHECK(p.x == 1.f);
		CHECK(p.y == 2.f);
		CHECK(p.z == 3.f);
	}

	SUBCASE("Delayed 2 components add with setting of a to-be-created entity") {
		TestWorld twld;
		ecs::CommandBufferST cb(wld);

		(void)wld.add<Position>();
		(void)wld.add<Acceleration>();

		const auto s = wld.size();
		auto tmp = cb.add();
		CHECK(wld.size() == s);

		cb.add<Position>(tmp, {1, 2, 3});
		cb.add<Acceleration>(tmp, {4, 5, 6});
		cb.commit();
		CHECK(wld.size() == s + 1); // + new entity

		auto e = wld.get(s);
		CHECK(wld.has<Position>(e));
		CHECK(wld.has<Acceleration>(e));

		auto p = wld.get<Position>(e);
		CHECK(p.x == 1.f);
		CHECK(p.y == 2.f);
		CHECK(p.z == 3.f);

		auto a = wld.get<Acceleration>(e);
		CHECK(a.x == 4.f);
		CHECK(a.y == 5.f);
		CHECK(a.z == 6.f);
	}

	SUBCASE("Delayed component removal from an existing entity") {
		TestWorld twld;
		ecs::CommandBufferST cb(wld);

		auto e = wld.add();
		wld.add<Position>(e, {1, 2, 3});

		cb.del<Position>(e);
		CHECK(wld.has<Position>(e));
		{
			auto p = wld.get<Position>(e);
			CHECK(p.x == 1.f);
			CHECK(p.y == 2.f);
			CHECK(p.z == 3.f);
		}

		cb.commit();
		CHECK_FALSE(wld.has<Position>(e));
	}

	SUBCASE("Delayed 2 component removal from an existing entity") {
		TestWorld twld;
		ecs::CommandBufferST cb(wld);

		auto e = wld.add();
		wld.add<Position>(e, {1, 2, 3});
		wld.add<Acceleration>(e, {4, 5, 6});

		cb.del<Position>(e);
		cb.del<Acceleration>(e);
		CHECK(wld.has<Position>(e));
		CHECK(wld.has<Acceleration>(e));
		{
			auto p = wld.get<Position>(e);
			CHECK(p.x == 1.f);
			CHECK(p.y == 2.f);
			CHECK(p.z == 3.f);

			auto a = wld.get<Acceleration>(e);
			CHECK(a.x == 4.f);
			CHECK(a.y == 5.f);
			CHECK(a.z == 6.f);
		}

		cb.commit();
		CHECK_FALSE(wld.has<Position>(e));
		CHECK_FALSE(wld.has<Acceleration>(e));
	}

	SUBCASE("Delayed non-trivial component setting of an existing entity") {
		TestWorld twld;
		ecs::CommandBufferST cb(wld);

		auto e = wld.add();

		cb.add<StringComponent>(e);
		cb.set<StringComponent>(e, {StringComponentDefaultValue});
		cb.add<StringComponent2>(e);
		CHECK_FALSE(wld.has<StringComponent>(e));
		CHECK_FALSE(wld.has<StringComponent2>(e));

		cb.commit();
		CHECK(wld.has<StringComponent>(e));
		CHECK(wld.has<StringComponent2>(e));

		auto s1 = wld.get<StringComponent>(e);
		CHECK(s1.value == StringComponentDefaultValue);
		auto s2 = wld.get<StringComponent2>(e);
		CHECK(s2.value == StringComponent2DefaultValue);
	}

	SUBCASE("Delayed entity deletion") {
		TestWorld twld;
		ecs::CommandBufferST cb(wld);

		auto e = wld.add();

		cb.del(e);
		CHECK(wld.has(e));

		cb.commit();
		CHECK_FALSE(wld.has(e));
	}
}

TEST_CASE_TEMPLATE("CommandBuffer - recorded component order", CmdBuffer, ecs::CommandBufferST, ecs::CommandBufferMT) {
	TestWorld twld;
	(void)wld.add<PositionNonTrivial>();
	CmdBuffer cb(wld);
	const auto marker = wld.add();

	for (uint32_t scenario = 0; scenario < 32; ++scenario) {
		const bool present = (scenario & 1) != 0;
		const bool deleteFirst = (scenario & 2) != 0;
		const bool withData = (scenario & 4) != 0;
		const bool withSet = (scenario & 8) != 0;
		const bool interleaved = (scenario & 16) != 0;
		CAPTURE(scenario);
		const auto e = wld.add();
		if (present)
			wld.add<PositionNonTrivial>(e, {1, 1, 1});

		if (deleteFirst)
			cb.template del<PositionNonTrivial>(e);
		if (withData)
			cb.template add<PositionNonTrivial>(e, {2, 2, 2});
		else
			cb.template add<PositionNonTrivial>(e);
		if (interleaved)
			cb.template add<PositionNonTrivial>(marker, {4, 4, 4});
		if (withSet)
			cb.template set<PositionNonTrivial>(e, {3, 3, 3});
		if (!deleteFirst)
			cb.template del<PositionNonTrivial>(e);
		cb.commit();

		CHECK(wld.has<PositionNonTrivial>(e) == deleteFirst);
		if (deleteFirst) {
			const auto p = wld.get<PositionNonTrivial>(e);
			CHECK(p.x == (withSet ? 3.0f : (withData ? 2.0f : 1.0f)));
			CHECK(p.y == (withSet ? 3.0f : 2.0f));
			CHECK(p.z == (withSet ? 3.0f : (withData ? 2.0f : 3.0f)));
		}
		if (interleaved)
			CHECK(wld.get<PositionNonTrivial>(marker).x == 4);
	}

	SUBCASE("Pair requests preserve delete and add order") {
		const auto relation = wld.add<CmdBufRelPayload>().entity;
		const auto target = wld.add<CmdBufRelTarget>().entity;
		const ecs::Pair pair(relation, target);
		for (uint32_t scenario = 0; scenario < 4; ++scenario) {
			const bool present = (scenario & 1) != 0;
			const bool deleteFirst = (scenario & 2) != 0;
			CAPTURE(scenario);
			const auto e = wld.add();
			if (present)
				wld.add(e, pair, CmdBufRelPayload{1, 1});
			if (deleteFirst)
				cb.del(e, pair);
			cb.add(e, pair, CmdBufRelPayload{2, 2});
			if (!deleteFirst)
				cb.del(e, pair);
			cb.commit();
			CHECK(wld.has(e, pair) == deleteFirst);
			if (deleteFirst)
				CHECK(wld.get<CmdBufRelPair>(e).x == 2);
		}

		const auto e = wld.add();
		wld.add(e, pair, CmdBufRelPayload{1, 1});
		cb.del(e, pair);
		cb.add(e, ecs::Pair(relation, marker));
		cb.add(e, pair, CmdBufRelPayload{2, 2});
		cb.commit();
		CHECK(wld.get<CmdBufRelPair>(e).x == 2);
	}

	SUBCASE("Separate commits preserve delete then add") {
		const auto e = wld.add();
		wld.add<PositionNonTrivial>(e, {1, 1, 1});
		cb.template del<PositionNonTrivial>(e);
		cb.commit();
		CHECK_FALSE(wld.has<PositionNonTrivial>(e));
		cb.template add<PositionNonTrivial>(e, {2, 2, 2});
		cb.commit();
		CHECK(wld.get<PositionNonTrivial>(e).x == 2);
	}

	SUBCASE("Unobserved payload replacement keeps the entity in its chunk row") {
		ecs::World reducedWorld;
		(void)reducedWorld.add<PositionNonTrivial>();
		CmdBuffer reducedBuffer(reducedWorld);
		const auto first = reducedWorld.add();
		const auto second = reducedWorld.add();
		reducedWorld.add<PositionNonTrivial>(first, {1, 1, 1});
		reducedWorld.add<PositionNonTrivial>(second, {9, 9, 9});
		const auto* before = &reducedWorld.get<PositionNonTrivial>(first);
		reducedBuffer.template del<PositionNonTrivial>(first);
		reducedBuffer.template add<PositionNonTrivial>(first, {2, 2, 2});
		reducedBuffer.commit();
		CHECK(&reducedWorld.get<PositionNonTrivial>(first) == before);
		CHECK(reducedWorld.get<PositionNonTrivial>(first).x == 2);
		CHECK(reducedWorld.get<PositionNonTrivial>(second).x == 9);
		reducedBuffer.template del<PositionNonTrivial>(first);
		reducedBuffer.template add<PositionNonTrivial>(first);
		reducedBuffer.commit();
		CHECK(&reducedWorld.get<PositionNonTrivial>(first) == before);
		CHECK(reducedWorld.get<PositionNonTrivial>(first).x == 1);
		CHECK(reducedWorld.get<PositionNonTrivial>(first).y == 2);
		CHECK(reducedWorld.get<PositionNonTrivial>(first).z == 3);
	}

	SUBCASE("Canceled membership still applies required component side effects") {
		const auto component = wld.add<PositionNonTrivial>().entity;
		wld.add(component, ecs::Pair(ecs::Requires, marker));
		const auto e = wld.add();
		cb.template add<PositionNonTrivial>(e, {2, 2, 2});
		cb.template del<PositionNonTrivial>(e);
		cb.commit();
		CHECK_FALSE(wld.has<PositionNonTrivial>(e));
		CHECK(wld.has(e, marker));
	}

	SUBCASE("Bare re-add restores empty tags") {
		(void)wld.add<CmdBufCtorTag>();
		const auto e = wld.add();
		wld.add<CmdBufCtorTag>(e);
		cb.template del<CmdBufCtorTag>(e);
		cb.template add<CmdBufCtorTag>(e);
		CmdBufCtorTag::constructed = 0;
		cb.commit();
		CHECK(wld.has<CmdBufCtorTag>(e));
		CHECK(wld.valid(e));
		CHECK(CmdBufCtorTag::constructed == 0);
	}

	SUBCASE("In-place replacement initializes fields omitted by a custom serializer") {
		(void)wld.add<CmdBufPartialPayload>();
		const auto e = wld.add();
		wld.add<CmdBufPartialPayload>(e, {1, 99});
		cb.template del<CmdBufPartialPayload>(e);
		cb.template add<CmdBufPartialPayload>(e, {2, 42});
		cb.commit();
		const auto& value = wld.get<CmdBufPartialPayload>(e);
		CHECK(value.serialized == 2);
		CHECK(value.omitted == 7);
	}

#if GAIA_ENABLE_ADD_DEL_HOOKS
	SUBCASE("Removal hooks retain the preceding payload write") {
		static uint32_t delHits;
		static float removedValue;
		delHits = 0;
		removedValue = 0;
		const auto& item = wld.add<PositionNonTrivial>();
		ecs::ComponentCache::hooks(item).func_del = //
				[](const ecs::World& world, const ecs::ComponentCacheItem&, ecs::Entity e) {
					++delHits;
					removedValue = world.get<PositionNonTrivial>(e).x;
				};
		const auto e = wld.add();
		wld.add<PositionNonTrivial>(e, {1, 1, 1});
		cb.template add<PositionNonTrivial>(e, {2, 2, 2});
		cb.template del<PositionNonTrivial>(e);
		cb.commit();
		CHECK(delHits == 1);
		CHECK(removedValue == 2);
		ecs::ComponentCache::hooks(item).func_del = nullptr;
	}
#endif

	SUBCASE("A queued re-add replaces the value at commit time") {
		const auto e = wld.add();
		wld.add<PositionNonTrivial>(e, {1, 1, 1});
		cb.template del<PositionNonTrivial>(e);
		cb.template add<PositionNonTrivial>(e, {2, 2, 2});
		wld.set<PositionNonTrivial>(e) = {3, 3, 3};
		cb.commit();
		CHECK(wld.get<PositionNonTrivial>(e).x == 2);
	}
	SUBCASE("Removal observes the preceding payload write") {
		const auto e = wld.add();
		wld.add<PositionNonTrivial>(e, {1, 1, 1});
		uint32_t delHits = 0;
		float removedValue = 0;
		(void)wld.observer()
				.event(ecs::ObserverEvent::OnDel)
				.all<PositionNonTrivial>()
				.on_each([&](const PositionNonTrivial& value) {
					++delHits;
					removedValue = value.x;
				})
				.entity();
		cb.template add<PositionNonTrivial>(e, {2, 2, 2});
		cb.template del<PositionNonTrivial>(e);
		cb.commit();
		CHECK(delHits == 1);
		CHECK(removedValue == 2);
	}

	SUBCASE("A rejected removal preserves the preceding write") {
		const auto component = wld.add<PositionNonTrivial>().entity;
		wld.add(component, ecs::Requires);
		const auto e = wld.add();
		wld.add<PositionNonTrivial>(e, {1, 1, 1});
		cb.template add<PositionNonTrivial>(e, {2, 2, 2});
		cb.template del<PositionNonTrivial>(e);
		cb.commit();
		CHECK(wld.has<PositionNonTrivial>(e));
		CHECK(wld.get<PositionNonTrivial>(e).x == 2);
	}

	SUBCASE("Exclusive pair add then delete does not restore the old target") {
		const auto relation = wld.add();
		wld.add(relation, ecs::Exclusive);
		wld.add(relation, ecs::DontFragment);
		const auto a = wld.add();
		const auto b = wld.add();
		const auto e = wld.add();
		wld.add(e, ecs::Pair(relation, a));
		cb.add(e, ecs::Pair(relation, b));
		cb.del(e, ecs::Pair(relation, b));
		cb.commit();
		CHECK_FALSE(wld.has(e, ecs::Pair(relation, ecs::All)));
	}

	SUBCASE("Sparse storage respects the same order with and without fragmentation") {
		for (uint32_t mode = 0; mode < 2; ++mode) {
			ecs::World sparseWorld;
			const auto component = sparseWorld.add<PositionSparse>().entity;
			if (mode != 0)
				sparseWorld.add(component, ecs::DontFragment);
			CmdBuffer sparseBuffer(sparseWorld);
			for (uint32_t scenario = 0; scenario < 4; ++scenario) {
				const auto e = sparseWorld.add();
				const bool deleteFirst = (scenario & 2) != 0;
				if ((scenario & 1) != 0)
					sparseWorld.add<PositionSparse>(e, {1, 1, 1});
				if (deleteFirst)
					sparseBuffer.template del<PositionSparse>(e);
				sparseBuffer.template add<PositionSparse>(e, {2, 2, 2});
				if (!deleteFirst)
					sparseBuffer.template del<PositionSparse>(e);
				sparseBuffer.commit();
				CHECK(sparseWorld.has<PositionSparse>(e) == deleteFirst);
				if (deleteFirst)
					CHECK(sparseWorld.get<PositionSparse>(e).x == 2);
			}
		}
	}

	SUBCASE("Longer sequences match direct World membership and values") {
		for (uint32_t initial = 0; initial < 2; ++initial) {
			for (uint32_t sequence = 0; sequence < 256; ++sequence) {
				CAPTURE(initial);
				CAPTURE(sequence);
				const auto direct = wld.add();
				const auto deferred = wld.add();
				if (initial != 0) {
					wld.add<PositionNonTrivial>(direct, {9, 9, 9});
					wld.add<PositionNonTrivial>(deferred, {9, 9, 9});
				}
				for (uint32_t step = 0; step < 4; ++step) {
					const uint32_t op = (sequence >> (step * 2)) & 3;
					const float value = (float)(step + 2);
					if (op == 0) {
						wld.add<PositionNonTrivial>(direct);
						cb.template add<PositionNonTrivial>(deferred);
					} else if (op == 1) {
						wld.add<PositionNonTrivial>(direct, {value, value, value});
						cb.template add<PositionNonTrivial>(deferred, {value, value, value});
					} else if (op == 2) {
						if (wld.has<PositionNonTrivial>(direct)) {
							wld.del<PositionNonTrivial>(direct);
							cb.template del<PositionNonTrivial>(deferred);
						}
					} else if (wld.has<PositionNonTrivial>(direct)) {
						wld.set<PositionNonTrivial>(direct) = {value, value, value};
						cb.template set<PositionNonTrivial>(deferred, {value, value, value});
					}
				}
				cb.commit();
				const bool present = wld.has<PositionNonTrivial>(direct);
				CHECK(wld.has<PositionNonTrivial>(deferred) == present);
				if (present) {
					const auto expected = wld.get<PositionNonTrivial>(direct);
					const auto actual = wld.get<PositionNonTrivial>(deferred);
					CHECK(actual.x == expected.x);
					CHECK(actual.y == expected.y);
					CHECK(actual.z == expected.z);
				}
			}
		}
	}
}

TEST_CASE("Sparse storage - chunk transitions construct payloads only in sparse store") {
	for (uint32_t mode = 0; mode < 2; ++mode) {
		CAPTURE(mode);
		TestWorld twld;
		(void)wld.add<Position>();
		if (mode != 0)
			(void)wld.add<SparseCtorProbe>();
		(void)wld.add<Acceleration>();
		(void)wld.add<Rotation>();
		(void)wld.add<SparseCtorProbe>();
		const auto e = wld.add();
		wld.add<Position>(e, {1, 2, 3});
		wld.add<Acceleration>(e, {4, 5, 6});
		wld.add<Rotation>(e, {7, 8, 9, 10});
		SparseCtorProbe::ctorCalls = 0;
		wld.add<SparseCtorProbe>(e);
		CHECK(SparseCtorProbe::ctorCalls == 1);
		CHECK(wld.get<SparseCtorProbe>(e).value == 17);
		CHECK(wld.get<Position>(e).x == 1);
		CHECK(wld.get<Acceleration>(e).y == 5);
		CHECK(wld.get<Rotation>(e).w == 10);

		wld.sset<SparseCtorProbe>(e).value = 91;
		wld.name(e, "sparse_ctor_source");
		SparseCtorProbe::ctorCalls = 0;
		const auto copy = wld.copy(e);
		CHECK(SparseCtorProbe::ctorCalls == 1);
		CHECK(wld.get<SparseCtorProbe>(copy).value == 91);
		CHECK(wld.get<Position>(copy).x == 1);
		CHECK(wld.get<Acceleration>(copy).y == 5);
		CHECK(wld.get<Rotation>(copy).w == 10);
		CHECK(wld.name(copy).empty());

		wld.add(e, ecs::Prefab);
		SparseCtorProbe::ctorCalls = 0;
		uint32_t count = 0;
		wld.instantiate_n(e, 2, [&](ecs::Entity instance) {
			++count;
			CHECK(wld.get<SparseCtorProbe>(instance).value == 91);
			CHECK(wld.get<Position>(instance).x == 1);
			CHECK(wld.get<Acceleration>(instance).y == 5);
			CHECK(wld.get<Rotation>(instance).w == 10);
		});
		CHECK(count == 2);
		CHECK(SparseCtorProbe::ctorCalls == 2);
		CHECK(wld.get<SparseCtorProbe>(e).value == 91);
	}
}

TEST_CASE_TEMPLATE(
		"CommandBuffer - standalone SoA payload recording", CmdBuffer, ecs::CommandBufferST, ecs::CommandBufferMT,
		ecs::CommandBufferPlainST, ecs::CommandBufferPlainMT) {
	TestWorld twld;
	using SoAPair = ecs::pair<PositionSoA, CmdBufRelTarget>;
	const auto component = wld.add<PositionSoA>().entity;
	const auto target = wld.add<CmdBufRelTarget>().entity;
	const ecs::Pair pair(component, target);
	const ecs::Entity pairEntity = pair;
	CmdBuffer cb(wld);
	for (uint32_t mode = 0; mode < 4; ++mode) {
		CAPTURE(mode);
		const auto e = wld.add();
		for (uint32_t step = 0; step < 2; ++step) {
			CAPTURE(step);
			const float x = 4.0f + (float)step * 3.0f;
			if (step == 0) {
				if (mode == 0)
					cb.template add<PositionSoA>(e, {x, x + 1, x + 2});
				else if (mode == 1)
					cb.add(e, component, PositionSoA{x, x + 1, x + 2});
				else if (mode == 2)
					cb.add(e, pair, PositionSoA{x, x + 1, x + 2});
				else
					cb.add(e, pairEntity, PositionSoA{x, x + 1, x + 2});
			} else {
				if (mode == 0)
					cb.template set<PositionSoA>(e, {x, x + 1, x + 2});
				else if (mode == 1)
					cb.set(e, component, PositionSoA{x, x + 1, x + 2});
				else if (mode == 2)
					cb.set(e, pair, PositionSoA{x, x + 1, x + 2});
				else
					cb.set(e, pairEntity, PositionSoA{x, x + 1, x + 2});
			}
			cb.commit();
			const auto value = mode < 2 ? wld.get<PositionSoA>(e) : wld.get<SoAPair>(e);
			CHECK(value.x == x);
			CHECK(value.y == x + 1);
			CHECK(value.z == x + 2);
		}
	}
}

TEST_CASE_TEMPLATE(
		"CommandBufferPlain - recorded World order", CmdBuffer, ecs::CommandBufferPlainST, ecs::CommandBufferPlainMT) {
	TestWorld twld;
	(void)wld.add<Position>();
	(void)wld.add<Acceleration>();
	(void)wld.add<PositionNonTrivial>();
	CmdBuffer cb(wld);

	SUBCASE("Component lifetimes match direct World calls") {
		for (uint32_t initial = 0; initial < 2; ++initial) {
			for (uint32_t sequence = 0; sequence < 64; ++sequence) {
				CAPTURE(initial);
				CAPTURE(sequence);
				const auto direct = wld.add();
				const auto deferred = wld.add();
				if (initial != 0) {
					wld.add<PositionNonTrivial>(direct, {9, 9, 9});
					wld.add<PositionNonTrivial>(deferred, {9, 9, 9});
				}
				for (uint32_t step = 0; step < 3; ++step) {
					const auto op = (sequence >> (step * 2)) & 3;
					const auto value = (float)(step + 2);
					if (op == 0 && !wld.has<PositionNonTrivial>(direct)) {
						wld.add<PositionNonTrivial>(direct);
						cb.template add<PositionNonTrivial>(deferred);
					} else if (op == 1 && !wld.has<PositionNonTrivial>(direct)) {
						wld.add<PositionNonTrivial>(direct, {value, value, value});
						cb.template add<PositionNonTrivial>(deferred, {value, value, value});
					} else if (op == 2 && wld.has<PositionNonTrivial>(direct)) {
						wld.del<PositionNonTrivial>(direct);
						cb.template del<PositionNonTrivial>(deferred);
					} else if (op == 3 && wld.has<PositionNonTrivial>(direct)) {
						wld.set<PositionNonTrivial>(direct) = {value, value, value};
						cb.template set<PositionNonTrivial>(deferred, {value, value, value});
					}
				}
				cb.commit();
				const auto present = wld.has<PositionNonTrivial>(direct);
				CHECK(wld.has<PositionNonTrivial>(deferred) == present);
				if (present) {
					const auto expected = wld.get<PositionNonTrivial>(direct);
					const auto actual = wld.get<PositionNonTrivial>(deferred);
					CHECK(actual.x == expected.x);
					CHECK(actual.y == expected.y);
					CHECK(actual.z == expected.z);
				}
			}
		}
	}

	SUBCASE("Observers retain interleaved entity and component order") {
		const auto first = wld.add();
		const auto second = wld.add();
		cnt::darray<uint32_t> observed;
		(void)wld.observer()
				.event(ecs::ObserverEvent::OnAdd)
				.all<Position>()
				.on_each([&](ecs::Entity e) {
					observed.push_back(e == first ? 11 : 21);
				})
				.entity();
		(void)wld.observer()
				.event(ecs::ObserverEvent::OnAdd)
				.all<Acceleration>()
				.on_each([&](ecs::Entity e) {
					observed.push_back(e == first ? 12 : 22);
				})
				.entity();
		cb.template add<Acceleration>(second, {1, 2, 3});
		cb.template add<Position>(first, {4, 5, 6});
		cb.template add<Position>(second, {7, 8, 9});
		cb.template add<Acceleration>(first, {10, 11, 12});
		CHECK(observed.empty());
		cb.commit();
		CHECK(observed.size() == 4);
		if (observed.size() != 4)
			return;
		CHECK(observed[0] == 22);
		CHECK(observed[1] == 11);
		CHECK(observed[2] == 21);
		CHECK(observed[3] == 12);
	}

	SUBCASE("Every recorded set remains observable") {
		const auto e = wld.add();
		wld.add<Position>(e, {1, 1, 1});
		cnt::darray<float> observed;
		(void)wld.observer()
				.event(ecs::ObserverEvent::OnSet)
				.all<Position>()
				.on_each([&](const Position& value) {
					observed.push_back(value.x);
				})
				.entity();
		cb.template set<Position>(e, {2, 2, 2});
		cb.template set<Position>(e, {3, 3, 3});
		cb.template set<Position>(e, {4, 4, 4});
		cb.commit();
		CHECK(observed.size() == 3);
		if (observed.size() != 3)
			return;
		CHECK(observed[0] == 2);
		CHECK(observed[1] == 3);
		CHECK(observed[2] == 4);
	}

	SUBCASE("Copies and instances observe source state at their recorded position") {
		for (uint32_t instantiate = 0; instantiate < 2; ++instantiate) {
			CAPTURE(instantiate);
			const auto source = instantiate != 0 ? wld.prefab() : wld.add();
			wld.add<Position>(source, {1, 1, 1});
			const auto firstDeferredId = wld.size();
			(void)(instantiate != 0 ? cb.instantiate(source) : cb.copy(source));
			cb.template set<Position>(source, {2, 2, 2});
			(void)(instantiate != 0 ? cb.instantiate(source) : cb.copy(source));
			cb.template set<Position>(source, {3, 3, 3});
			cb.commit();
			const auto before = wld.get(firstDeferredId);
			const auto after = wld.get(firstDeferredId + 1);
			CHECK(wld.get<Position>(before).x == 1);
			CHECK(wld.get<Position>(after).x == 2);
			CHECK(wld.get<Position>(source).x == 3);
			if (instantiate != 0) {
				CHECK(wld.has_direct(before, ecs::Pair(ecs::Is, source)));
				CHECK(wld.has_direct(after, ecs::Pair(ecs::Is, source)));
				CHECK_FALSE(wld.has_direct(before, ecs::Prefab));
			}
		}
	}

	SUBCASE("Temporary sources and pair endpoints resolve after their creation") {
		const auto firstDeferredId = wld.size();
		const auto source = cb.add();
		const auto relation = cb.add();
		const auto target = cb.add();
		cb.template add<Position>(source, {1, 2, 3});
		cb.add(source, ecs::Pair(relation, target));
		cb.template set<Position>(source, {4, 5, 6});
		const auto copy = cb.copy(source);
		cb.template set<Position>(source, {7, 8, 9});
		cb.template add<Acceleration>(copy, {10, 11, 12});
		cb.commit();
		const auto realSource = wld.get(firstDeferredId);
		const auto realCopy = wld.get(firstDeferredId + 3);
		const ecs::Pair pair(wld.get(firstDeferredId + 1), wld.get(firstDeferredId + 2));
		CHECK(wld.has(realSource, pair));
		CHECK(wld.has(realCopy, pair));
		CHECK(wld.get<Position>(realSource).x == 7);
		CHECK(wld.get<Position>(realCopy).x == 4);
		CHECK(wld.get<Acceleration>(realCopy).x == 10);
	}

	SUBCASE("Temporary parents exist before instances are created") {
		const auto prefab = wld.prefab();
		wld.add<Position>(prefab, {1, 2, 3});
		const auto firstDeferredId = wld.size();
		const auto parent = cb.add();
		cb.instantiate_n(prefab, parent, 2, [&](ecs::Entity instance) {
			cb.template set<Position>(instance, {4, 5, 6});
		});
		cb.commit();
		const auto realParent = wld.get(firstDeferredId);
		CHECK(wld.query().is(prefab).count() == 2);
		wld.query().is(prefab).each([&](ecs::Entity instance) {
			CHECK(wld.has(instance, ecs::Pair(ecs::Parent, realParent)));
			CHECK(wld.get<Position>(instance).x == 4);
		});
	}

	SUBCASE("Creation followed by deletion remains observable") {
		cnt::darray<float> observed;
		ecs::Entity removed = ecs::EntityBad;
		(void)wld.observer()
				.event(ecs::ObserverEvent::OnAdd)
				.all<Position>()
				.on_each([&](const Position& value) {
					observed.push_back(value.x);
				})
				.entity();
		(void)wld.observer()
				.event(ecs::ObserverEvent::OnDel)
				.all<Position>()
				.on_each([&](ecs::Entity e, const Position& value) {
					removed = e;
					observed.push_back(-value.x);
				})
				.entity();
		const auto e = cb.add();
		cb.template add<Position>(e, {7, 8, 9});
		cb.del(e);
		cb.commit();
		CHECK(observed.size() == 2);
		if (observed.size() != 2)
			return;
		CHECK(observed[0] == 7);
		CHECK(observed[1] == -7);
		CHECK(removed != ecs::EntityBad);
		CHECK_FALSE(wld.has(removed));
	}

	SUBCASE("Entity deletion precedes later component observations") {
		const auto first = wld.add();
		const auto second = wld.add();
		uint32_t hits = 0;
		(void)wld.observer()
				.event(ecs::ObserverEvent::OnAdd)
				.all<Position>()
				.on_each([&](const Position&) {
					++hits;
					CHECK_FALSE(wld.has(first));
				})
				.entity();
		cb.del(first);
		cb.template add<Position>(second, {1, 2, 3});
		cb.commit();
		CHECK(hits == 1);
	}

	SUBCASE("Serialized non-trivial values and temporary mappings survive buffer reuse") {
		(void)wld.add<StringComponent>();
		cb.commit();
		for (uint32_t round = 0; round < 3; ++round) {
			CAPTURE(round);
			const auto firstDeferredId = wld.size();
			const auto e = cb.add();
			cb.template add<StringComponent>(e, {StringComponentDefaultValue});
			cb.template set<StringComponent>(e, {StringComponent2DefaultValue});
			(void)cb.copy(e);
			cb.template del<StringComponent>(e);
			cb.template add<StringComponent>(e, {StringComponentEmptyValue});
			cb.commit();
			CHECK(wld.get<StringComponent>(wld.get(firstDeferredId)).value == StringComponentEmptyValue);
			CHECK(wld.get<StringComponent>(wld.get(firstDeferredId + 1)).value == StringComponent2DefaultValue);
			cb.commit();
		}
	}
}

TEST_CASE_TEMPLATE(
		"CommandBuffer - per-entity structural batches", CmdBuffer, ecs::CommandBufferST, ecs::CommandBufferMT) {
	TestWorld twld;
	(void)wld.add<Position>();
	(void)wld.add<Acceleration>();
	(void)wld.add<Rotation>();
	(void)wld.add<PositionNonTrivial>();
	(void)wld.add<CmdBufPartialPayload>();
	CmdBuffer cb(wld);

	SUBCASE("Multiple additions preserve payloads with sorted and interleaved recording") {
		for (uint32_t mode = 0; mode < 2; ++mode) {
			CAPTURE(mode);
			const ecs::Entity entities[] = {wld.add(), wld.add(), wld.add()};
			if (mode == 0) {
				for (auto e: entities) {
					cb.template add<Position>(e, {4, 5, 6});
					cb.template add<Acceleration>(e, {7, 8, 9});
					cb.template add<Rotation>(e, {10, 11, 12, 13});
					cb.template add<PositionNonTrivial>(e);
				}
			} else {
				for (uint32_t i = 3; i > 0; --i)
					cb.template add<PositionNonTrivial>(entities[i - 1]);
				for (uint32_t i = 3; i > 0; --i)
					cb.template add<Rotation>(entities[i - 1], {10, 11, 12, 13});
				for (uint32_t i = 3; i > 0; --i)
					cb.template add<Acceleration>(entities[i - 1], {7, 8, 9});
				for (uint32_t i = 3; i > 0; --i)
					cb.template add<Position>(entities[i - 1], {4, 5, 6});
			}
			cb.commit();
			for (auto e: entities) {
				CHECK(wld.get<Position>(e).x == 4);
				CHECK(wld.get<Position>(e).z == 6);
				CHECK(wld.get<Acceleration>(e).y == 8);
				CHECK(wld.get<Rotation>(e).w == 13);
				const auto& value = wld.get<PositionNonTrivial>(e);
				CHECK(value.x == 1);
				CHECK(value.y == 2);
				CHECK(value.z == 3);
			}
		}
	}

	SUBCASE("Mixed additions removals and sets preserve retained and neighboring values") {
		(void)wld.add<StringComponent>();
		const auto e = wld.add();
		const auto neighbor = wld.add();
		const ecs::Entity entities[] = {e, neighbor};
		for (auto entity: entities) {
			wld.add<StringComponent>(entity, {StringComponentDefaultValue});
			wld.add<Position>(entity, {1, 2, 3});
			wld.add<Acceleration>(entity, {4, 5, 6});
			wld.add<Rotation>(entity, {7, 8, 9, 10});
		}
		cb.template add<PositionNonTrivial>(e);
		cb.template del<Acceleration>(e);
		cb.template set<Rotation>(e, {11, 12, 13, 14});
		cb.template del<Position>(e);
		cb.template add<CmdBufPartialPayload>(e, {15, 99});
		cb.commit();
		CHECK_FALSE(wld.has<Position>(e));
		CHECK_FALSE(wld.has<Acceleration>(e));
		CHECK(wld.get<Rotation>(e).x == 11);
		CHECK(wld.get<Rotation>(e).w == 14);
		CHECK(wld.get<PositionNonTrivial>(e).y == 2);
		CHECK(wld.get<CmdBufPartialPayload>(e).serialized == 15);
		CHECK(wld.get<CmdBufPartialPayload>(e).omitted == 7);
		CHECK(wld.get<Position>(neighbor).x == 1);
		CHECK(wld.get<Acceleration>(neighbor).y == 5);
		CHECK(wld.get<Rotation>(neighbor).w == 10);
		CHECK_FALSE(wld.has<PositionNonTrivial>(neighbor));
		CHECK_FALSE(wld.has<CmdBufPartialPayload>(neighbor));
		CHECK(wld.get<StringComponent>(e).value == StringComponentDefaultValue);
		CHECK(wld.get<StringComponent>(neighbor).value == StringComponentDefaultValue);
	}

	SUBCASE("Table SoA payloads coexist with other additions") {
		(void)wld.add<PositionSoA>();
		const auto e = wld.add();
		cb.template add<PositionSoA>(e, {4, 5, 6});
		cb.template add<Acceleration>(e, {7, 8, 9});
		cb.commit();
		CHECK(wld.get<PositionSoA>(e).x == 4);
		CHECK(wld.get<PositionSoA>(e).y == 5);
		CHECK(wld.get<PositionSoA>(e).z == 6);
		CHECK(wld.get<Acceleration>(e).y == 8);
	}

	SUBCASE("Re-added lifetimes initialize after other components change archetype") {
		const auto e = wld.add();
		wld.add<PositionNonTrivial>(e, {9, 9, 9});
		wld.add<CmdBufPartialPayload>(e, {1, 99});
		wld.add<Acceleration>(e, {4, 5, 6});
		cb.template del<PositionNonTrivial>(e);
		cb.template del<CmdBufPartialPayload>(e);
		cb.template add<Position>(e, {3, 4, 5});
		cb.template add<PositionNonTrivial>(e);
		cb.template add<CmdBufPartialPayload>(e, {2, 42});
		cb.template del<Acceleration>(e);
		cb.commit();
		const auto& position = wld.get<PositionNonTrivial>(e);
		CHECK(position.x == 1);
		CHECK(position.y == 2);
		CHECK(position.z == 3);
		CHECK(wld.get<CmdBufPartialPayload>(e).serialized == 2);
		CHECK(wld.get<CmdBufPartialPayload>(e).omitted == 7);
		CHECK(wld.get<Position>(e).x == 3);
		CHECK_FALSE(wld.has<Acceleration>(e));
	}

	SUBCASE("Temporary allocations and copies accept multiple component groups") {
		const auto source = wld.add();
		wld.add<Position>(source, {1, 2, 3});
		const auto firstId = wld.size();
		const auto first = cb.add();
		cb.template add<PositionNonTrivial>(first);
		const auto second = cb.copy(source);
		cb.template add<Acceleration>(second, {4, 5, 6});
		cb.template add<Position>(first, {7, 8, 9});
		cb.template set<Position>(second, {10, 11, 12});
		cb.template add<Rotation>(first, {13, 14, 15, 16});
		cb.template add<PositionNonTrivial>(second);
		cb.commit();
		const auto firstEntity = wld.get(firstId);
		const auto secondEntity = wld.get(firstId + 1);
		CHECK(wld.get<Position>(firstEntity).x == 7);
		CHECK(wld.get<Rotation>(firstEntity).w == 16);
		CHECK(wld.get<PositionNonTrivial>(firstEntity).y == 2);
		CHECK(wld.get<Position>(secondEntity).x == 10);
		CHECK(wld.get<Acceleration>(secondEntity).z == 6);
		CHECK(wld.get<PositionNonTrivial>(secondEntity).z == 3);
		CHECK(wld.get<Position>(source).x == 1);
		CHECK_FALSE(wld.has<Acceleration>(source));
	}

	SUBCASE("Inherited values become local overrides without changing the base") {
		const auto component = wld.add<Position>().entity;
		wld.add(component, ecs::Pair(ecs::OnInstantiate, ecs::Inherit));
		const auto base = wld.add();
		wld.add<Position>(base, {1, 2, 3});
		const auto e = wld.add();
		wld.as(e, base);
		CHECK_FALSE(wld.has_direct(e, component));
		cb.template add<Acceleration>(e, {4, 5, 6});
		cb.template add<Position>(e, {7, 8, 9});
		cb.commit();
		CHECK(wld.has_direct(e, component));
		CHECK(wld.get<Position>(e).x == 7);
		CHECK(wld.get<Acceleration>(e).z == 6);
		CHECK(wld.get<Position>(base).x == 1);
		CHECK_FALSE(wld.has<Acceleration>(base));
	}

	SUBCASE("More component groups than batch capacity retain normal replay") {
		const auto e = wld.add();
		ecs::Entity tags[ecs::ChunkHeader::MAX_COMPONENTS + 1];
		for (auto& tag: tags) {
			tag = wld.add();
			cb.add(e, tag);
			cb.del(e, tag);
		}
		cb.template add<Position>(e, {1, 2, 3});
		cb.template add<Acceleration>(e, {4, 5, 6});
		cb.commit();
		for (auto tag: tags)
			CHECK_FALSE(wld.has(e, tag));
		CHECK(wld.get<Position>(e).x == 1);
		CHECK(wld.get<Acceleration>(e).z == 6);
	}

	SUBCASE("Removal observers retain preceding writes and multi-component membership") {
		const auto e = wld.add();
		wld.add<Position>(e, {1, 1, 1});
		wld.add<Acceleration>(e, {9, 9, 9});
		uint32_t delHits = 0;
		float removedValue = 0;
		float accompanyingValue = 0;
		(void)wld.observer()
				.event(ecs::ObserverEvent::OnDel)
				.all<Position>()
				.all<Acceleration>()
				.on_each([&](const Position& position, const Acceleration& acceleration) {
					++delHits;
					removedValue = position.x;
					accompanyingValue = acceleration.x;
				})
				.entity();
		cb.template set<Position>(e, {2, 2, 2});
		cb.template del<Position>(e);
		cb.template del<Acceleration>(e);
		cb.template add<Rotation>(e, {3, 4, 5, 6});
		cb.commit();
		CHECK(delHits == 1);
		CHECK(removedValue == 2);
		CHECK(accompanyingValue == 9);
		CHECK_FALSE(wld.has<Position>(e));
		CHECK_FALSE(wld.has<Acceleration>(e));
		CHECK(wld.get<Rotation>(e).w == 6);
	}

	SUBCASE("Set observers retain membership before other component groups replay") {
		const auto e = wld.add();
		wld.add<Position>(e, {1, 1, 1});
		wld.add<Acceleration>(e, {9, 9, 9});
		uint32_t setHits = 0;
		(void)wld.observer()
				.event(ecs::ObserverEvent::OnSet)
				.all<Position>()
				.on_each([&](const Position& position) {
					++setHits;
					CHECK(position.x == 2);
					CHECK(wld.has<Acceleration>(e));
					CHECK_FALSE(wld.has<Rotation>(e));
				})
				.entity();
		cb.template set<Position>(e, {2, 2, 2});
		cb.template del<Acceleration>(e);
		cb.template add<Rotation>(e, {3, 4, 5, 6});
		cb.commit();
		CHECK(setHits == 1);
		CHECK_FALSE(wld.has<Acceleration>(e));
		CHECK(wld.get<Rotation>(e).w == 6);
	}

#if GAIA_ENABLE_ADD_DEL_HOOKS
	SUBCASE("Removal hooks retain preceding writes before other component groups replay") {
		static uint32_t delHits;
		delHits = 0;
		const auto& item = wld.add<Position>();
		ecs::ComponentCache::hooks(item).func_del = //
				[](const ecs::World& world, const ecs::ComponentCacheItem&, ecs::Entity e) {
					++delHits;
					CHECK(world.get<Position>(e).x == 2);
					CHECK(world.has<Acceleration>(e));
					CHECK_FALSE(world.has<Rotation>(e));
				};
		const auto e = wld.add();
		wld.add<Position>(e, {1, 1, 1});
		wld.add<Acceleration>(e, {9, 9, 9});
		cb.template set<Position>(e, {2, 2, 2});
		cb.template del<Position>(e);
		cb.template del<Acceleration>(e);
		cb.template add<Rotation>(e, {3, 4, 5, 6});
		cb.commit();
		CHECK(delHits == 1);
		CHECK_FALSE(wld.has<Position>(e));
		CHECK_FALSE(wld.has<Acceleration>(e));
		CHECK(wld.get<Rotation>(e).w == 6);
		ecs::ComponentCache::hooks(item).func_del = nullptr;
	}
#endif

#if GAIA_ENABLE_ADD_DEL_HOOKS
	SUBCASE("A late removal hook retains grouped replay after two eligible component groups") {
		static uint32_t delHits;
		delHits = 0;
		const auto& item = wld.add<Rotation>();
		ecs::ComponentCache::hooks(item).func_del = //
				[](const ecs::World& world, const ecs::ComponentCacheItem&, ecs::Entity e) {
					++delHits;
					CHECK(world.get<Position>(e).x == 2);
					CHECK_FALSE(world.has<Acceleration>(e));
					CHECK(world.get<Rotation>(e).w == 6);
				};
		const auto direct = wld.add();
		const auto e = wld.add();
		const ecs::Entity entities[] = {direct, e};
		for (auto entity: entities) {
			wld.add<Position>(entity, {1, 1, 1});
			wld.add<Acceleration>(entity, {9, 9, 9});
			wld.add<Rotation>(entity, {1, 1, 1, 1});
		}
		wld.set<Position>(direct) = {2, 2, 2};
		wld.del<Acceleration>(direct);
		wld.set<Rotation>(direct) = {3, 4, 5, 6};
		wld.del<Rotation>(direct);
		CHECK(delHits == 1);
		delHits = 0;
		cb.template set<Rotation>(e, {3, 4, 5, 6});
		cb.template del<Rotation>(e);
		cb.template del<Acceleration>(e);
		cb.template set<Position>(e, {2, 2, 2});
		cb.commit();
		CHECK(delHits == 1);
		CHECK(wld.get<Position>(e).x == 2);
		CHECK_FALSE(wld.has<Acceleration>(e));
		CHECK_FALSE(wld.has<Rotation>(e));
		ecs::ComponentCache::hooks(item).func_del = nullptr;
	}
#endif

#if GAIA_ENABLE_ADD_DEL_HOOKS
	SUBCASE("Entity deletion follows a batched prefix and replays the remaining payload once") {
		static uint32_t delHits;
		delHits = 0;
		const auto& item = wld.add<Rotation>();
		ecs::ComponentCache::hooks(item).func_del = //
				[](const ecs::World& world, const ecs::ComponentCacheItem&, ecs::Entity e) {
					++delHits;
					CHECK(world.get<Position>(e).x == 2);
					CHECK(world.get<Acceleration>(e).y == 5);
					CHECK(world.get<Rotation>(e).w == 6);
				};
		const auto e = wld.add();
		wld.add<Rotation>(e, {1, 1, 1, 1});
		cb.template set<Rotation>(e, {3, 4, 5, 6});
		cb.template add<Acceleration>(e, {4, 5, 6});
		cb.template add<Position>(e, {2, 2, 2});
		cb.del(e);
		cb.commit();
		CHECK_FALSE(wld.has(e));
		CHECK(delHits == 1);
		ecs::ComponentCache::hooks(item).func_del = nullptr;
	}
#endif

	SUBCASE("A late protected component retains its preceding write after a batched prefix") {
		wld.add(wld.add<Rotation>().entity, ecs::Requires);
		const auto e = wld.add();
		wld.add<Position>(e, {1, 1, 1});
		wld.add<Acceleration>(e, {9, 9, 9});
		wld.add<Rotation>(e, {1, 1, 1, 1});
		cb.template set<Rotation>(e, {3, 4, 5, 6});
		cb.template del<Rotation>(e);
		cb.template del<Acceleration>(e);
		cb.template set<Position>(e, {2, 2, 2});
		cb.commit();
		CHECK(wld.get<Position>(e).x == 2);
		CHECK_FALSE(wld.has<Acceleration>(e));
		CHECK(wld.has<Rotation>(e));
		CHECK(wld.get<Rotation>(e).x == 3);
		CHECK(wld.get<Rotation>(e).w == 6);
	}

	SUBCASE("Required components keep their preceding value beside other structural changes") {
		wld.add(wld.add<Position>().entity, ecs::Requires);
		const auto e = wld.add();
		wld.add<Position>(e, {1, 1, 1});
		wld.add<Acceleration>(e, {9, 9, 9});
		cb.template set<Position>(e, {2, 2, 2});
		cb.template del<Position>(e);
		cb.template del<Acceleration>(e);
		cb.template add<Rotation>(e, {3, 4, 5, 6});
		cb.commit();
		CHECK(wld.has<Position>(e));
		CHECK(wld.get<Position>(e).x == 2);
		CHECK_FALSE(wld.has<Acceleration>(e));
		CHECK(wld.get<Rotation>(e).w == 6);
	}

	SUBCASE("Sparse lifetime changes coexist with table additions and removals") {
		for (uint32_t mode = 0; mode < 4; ++mode) {
			CAPTURE(mode);
			ecs::World sparseWorld;
			if ((mode & 2) != 0) {
				(void)sparseWorld.add<Position>();
				(void)sparseWorld.add<Acceleration>();
			}
			const auto component = sparseWorld.add<PositionSparse>().entity;
			if ((mode & 1) != 0)
				sparseWorld.add(component, ecs::DontFragment);
			(void)sparseWorld.add<Position>();
			(void)sparseWorld.add<Acceleration>();
			CmdBuffer sparseBuffer(sparseWorld);
			const auto e = sparseWorld.add();
			sparseWorld.add<PositionSparse>(e, {1, 1, 1});
			sparseWorld.add<Position>(e, {9, 9, 9});
			sparseBuffer.template del<PositionSparse>(e);
			sparseBuffer.template add<Acceleration>(e, {3, 4, 5});
			sparseBuffer.template add<PositionSparse>(e, {2, 2, 2});
			sparseBuffer.template del<Position>(e);
			sparseBuffer.commit();
			CHECK(sparseWorld.get<PositionSparse>(e).x == 2);
			CHECK(sparseWorld.get<Acceleration>(e).z == 5);
			CHECK_FALSE(sparseWorld.has<Position>(e));
		}
	}
}

TEST_CASE("CommandBuffer - instantiate prefab") {
	SUBCASE("Drops Prefab, adds Is, copies data, and skips the prefab name") {
		TestWorld twld;
		ecs::CommandBufferST cb(wld);

		const auto animal = wld.add();
		const auto prefab = wld.prefab();
		wld.as(prefab, animal);
		wld.name(prefab, "prefab_animal");
		wld.add<Position>(prefab, {7, 0, 0});

		(void)cb.instantiate(prefab);
		CHECK(wld.query().is(prefab).count() == 0);

		cb.commit();

		auto q = wld.query().is(prefab);
		CHECK(q.count() == 1);

		ecs::Entity instance = ecs::EntityBad;
		q.each([&](ecs::Entity e) {
			instance = e;
		});
		CHECK(instance != ecs::EntityBad);
		CHECK_FALSE(wld.has_direct(instance, ecs::Prefab));
		CHECK(wld.has_direct(instance, ecs::Pair(ecs::Is, prefab)));
		CHECK_FALSE(wld.has_direct(instance, ecs::Pair(ecs::Is, animal)));
		CHECK(wld.has(instance, ecs::Pair(ecs::Is, animal)));
		CHECK(wld.get<Position>(instance).x == 7.0f);
		CHECK(wld.name(instance).empty());
		CHECK(wld.name(prefab) == "prefab_animal");
	}

	SUBCASE("Per-instance writes override copied prefab data") {
		TestWorld twld;
		ecs::CommandBufferST cb(wld);

		const auto prefab = wld.prefab();
		wld.add<Position>(prefab, {1, 2, 3});

		const auto tmp = cb.instantiate(prefab);
		cb.set<Position>(tmp, {9, 8, 7});
		cb.commit();

		auto q = wld.query().is(prefab);
		CHECK(q.count() == 1);
		q.each([&](ecs::Entity e) {
			CHECK(wld.get<Position>(e).x == 9.0f);
			CHECK(wld.get<Position>(e).y == 8.0f);
			CHECK(wld.get<Position>(e).z == 7.0f);
		});
	}

	SUBCASE("Instantiate plus delete cancels the spawn") {
		TestWorld twld;
		ecs::CommandBufferST cb(wld);

		const auto prefab = wld.prefab();
		wld.add<Position>(prefab, {1, 2, 3});

		const auto tmp = cb.instantiate(prefab);
		cb.del(tmp);
		cb.commit();

		CHECK(wld.query().is(prefab).count() == 0);
		CHECK(wld.query().all<Position>().count() == 0);
	}

	SUBCASE("instantiate_n records per-instance writes") {
		TestWorld twld;
		ecs::CommandBufferST cb(wld);

		const auto prefab = wld.prefab();
		wld.add<Position>(prefab, {1, 2, 3});

		uint32_t i = 0;
		cb.instantiate_n(prefab, 3, [&](ecs::Entity e) {
			cb.set<Position>(e, {(float)i, 0, 0});
			++i;
		});
		cb.commit();

		auto q = wld.query().all<Position>().is(prefab);
		CHECK(q.count() == 3);

		bool seen[3]{};
		q.each([&](const Position& p) {
			CHECK(p.x >= 0.0f);
			CHECK(p.x <= 2.0f);
			seen[(uint32_t)p.x] = true;
		});
		CHECK(seen[0]);
		CHECK(seen[1]);
		CHECK(seen[2]);
	}

	SUBCASE("instantiate_n with zero count does nothing") {
		TestWorld twld;
		ecs::CommandBufferST cb(wld);

		const auto prefab = wld.prefab();
		wld.add<Position>(prefab, {1, 2, 3});

		cb.instantiate_n(prefab, 0);
		cb.instantiate_n(prefab, wld.add(), 0);
		cb.commit();

		CHECK(wld.query().is(prefab).count() == 0);
	}

	SUBCASE("Parented instantiate attaches Parent to the spawned root") {
		TestWorld twld;
		ecs::CommandBufferST cb(wld);

		const auto scene = wld.add();
		const auto prefab = wld.prefab();
		wld.add<Position>(prefab, {1, 0, 0});

		cb.instantiate_n(prefab, scene, 2);
		cb.commit();

		auto q = wld.query().is(prefab);
		CHECK(q.count() == 2);
		q.each([&](ecs::Entity e) {
			CHECK(wld.has(e, ecs::Pair(ecs::Parent, scene)));
		});
	}

	SUBCASE("Parented instantiate accepts a temporary parent") {
		struct CmdBufSceneTag {};

		TestWorld twld;
		(void)wld.add<CmdBufSceneTag>();
		ecs::CommandBufferST cb(wld);

		const auto prefab = wld.prefab();
		wld.add<Position>(prefab, {1, 0, 0});

		const auto sceneTmp = cb.add();
		cb.add<CmdBufSceneTag>(sceneTmp);
		(void)cb.instantiate(prefab, sceneTmp);
		cb.commit();

		ecs::Entity scene = ecs::EntityBad;
		wld.query().all<CmdBufSceneTag>().each([&](ecs::Entity e) {
			scene = e;
		});
		CHECK(scene != ecs::EntityBad);

		auto q = wld.query().is(prefab);
		CHECK(q.count() == 1);
		q.each([&](ecs::Entity e) {
			CHECK(wld.has(e, ecs::Pair(ecs::Parent, scene)));
		});
	}

	SUBCASE("Recurses Parent-owned prefab children") {
		TestWorld twld;
		ecs::CommandBufferST cb(wld);

		const auto rootPrefab = wld.prefab();
		const auto childPrefab = wld.prefab();
		wld.parent(childPrefab, rootPrefab);
		wld.add<Position>(rootPrefab, {1, 0, 0});
		wld.add<Position>(childPrefab, {2, 0, 0});

		(void)cb.instantiate(rootPrefab);
		cb.commit();

		ecs::Entity rootInstance = ecs::EntityBad;
		wld.query().is(rootPrefab).each([&](ecs::Entity e) {
			rootInstance = e;
		});
		CHECK(rootInstance != ecs::EntityBad);

		const auto childInstance = wld.find_prefab_instance(rootInstance, childPrefab);
		CHECK(childInstance != ecs::EntityBad);
		CHECK_FALSE(wld.has_direct(rootInstance, ecs::Prefab));
		CHECK_FALSE(wld.has_direct(childInstance, ecs::Prefab));
		CHECK(wld.has_direct(childInstance, ecs::Pair(ecs::Is, childPrefab)));
		CHECK(wld.has(childInstance, ecs::Pair(ecs::Parent, rootInstance)));
		CHECK(wld.get<Position>(childInstance).x == 2.0f);
	}

	SUBCASE("Recurses ChildOf-owned prefab children") {
		TestWorld twld;
		ecs::CommandBufferST cb(wld);

		const auto rootPrefab = wld.prefab();
		const auto childPrefab = wld.prefab();
		wld.child(childPrefab, rootPrefab);
		wld.add<Position>(rootPrefab, {1, 0, 0});
		wld.add<Position>(childPrefab, {2, 0, 0});

		(void)cb.instantiate(rootPrefab);
		cb.commit();

		ecs::Entity rootInstance = ecs::EntityBad;
		wld.query().is(rootPrefab).each([&](ecs::Entity e) {
			rootInstance = e;
		});
		const auto childInstance = wld.find_prefab_instance(rootInstance, childPrefab);
		CHECK(childInstance != ecs::EntityBad);
		CHECK(wld.has(childInstance, ecs::Pair(ecs::ChildOf, rootInstance)));
		CHECK(wld.get<Position>(childInstance).x == 2.0f);
	}

	SUBCASE("Non-prefab source falls back to copy") {
		TestWorld twld;
		ecs::CommandBufferST cb(wld);

		const auto animal = wld.add();
		wld.name(animal, "animal");
		wld.add<Position>(animal, {4, 5, 6});

		(void)cb.instantiate(animal);
		cb.commit();

		auto q = wld.query().all<Position>();
		CHECK(q.count() == 2);

		uint32_t copies = 0;
		q.each([&](ecs::Entity e) {
			if (e == animal)
				return;
			++copies;
			CHECK_FALSE(wld.has_direct(e, ecs::Prefab));
			CHECK_FALSE(wld.has_direct(e, ecs::Pair(ecs::Is, animal)));
			CHECK(wld.name(e).empty());
			CHECK(wld.get<Position>(e).x == 4.0f);
		});
		CHECK(copies == 1);
	}

	SUBCASE("Respects DontInherit policy") {
		TestWorld twld;
		ecs::CommandBufferST cb(wld);

		const auto prefab = wld.prefab();
		const auto position = wld.add<Position>().entity;
		wld.add<Position>(prefab, {7, 0, 0});
		wld.add<Scale>(prefab, {3, 0, 0});
		wld.add(position, ecs::Pair(ecs::OnInstantiate, ecs::DontInherit));

		(void)cb.instantiate(prefab);
		cb.commit();

		ecs::Entity instance = ecs::EntityBad;
		wld.query().is(prefab).each([&](ecs::Entity e) {
			instance = e;
		});
		CHECK_FALSE(wld.has<Position>(instance));
		CHECK(wld.has<Scale>(instance));
		CHECK(wld.get<Scale>(instance).x == 3.0f);
	}

	SUBCASE("Locked query iteration queues instantiate until unlock") {
		struct CmdBufPrefabSpawner {};

		TestWorld twld;
		(void)wld.add<CmdBufPrefabSpawner>();

		const auto prefab = wld.prefab();
		wld.add<Position>(prefab, {1, 2, 3});
		const auto spawner = wld.add();
		wld.add<CmdBufPrefabSpawner>(spawner);

		uint32_t queued = 0;
		wld.query().all<CmdBufPrefabSpawner>().each([&](ecs::Iter& it) {
			auto& cb = it.cmd_buffer_st();
			GAIA_EACH(it) {
				const auto tmp = cb.instantiate(prefab);
				cb.set<Position>(tmp, {9, 0, 0});
				++queued;
			}
		});

		CHECK(queued == 1);
		auto q = wld.query().is(prefab);
		CHECK(q.count() == 1);
		q.each([&](ecs::Entity e) {
			CHECK(wld.get<Position>(e).x == 9.0f);
		});
	}

	SUBCASE("CommandBufferMT instantiate uses the same Prefab and Is rules") {
		TestWorld twld;
		ecs::CommandBufferMT cb(wld);

		const auto prefab = wld.prefab();
		wld.add<Position>(prefab, {1, 2, 3});

		cb.instantiate_n(prefab, 2);
		cb.commit();

		CHECK(wld.query().is(prefab).count() == 2);
		wld.query().is(prefab).each([&](ecs::Entity e) {
			CHECK_FALSE(wld.has_direct(e, ecs::Prefab));
			CHECK(wld.has_direct(e, ecs::Pair(ecs::Is, prefab)));
			CHECK(wld.get<Position>(e).x == 1.0f);
		});
	}

	SUBCASE("Copies sparse prefab payload") {
		TestWorld twld;
		ecs::CommandBufferST cb(wld);

		const auto prefab = wld.prefab();
		wld.add<PositionSparse>(prefab, {1.0f, 2.0f, 3.0f});

		(void)cb.instantiate(prefab);
		cb.commit();

		ecs::Entity instance = ecs::EntityBad;
		wld.query().is(prefab).each([&](ecs::Entity e) {
			instance = e;
		});
		CHECK(wld.has<PositionSparse>(instance));
		CHECK(wld.get<PositionSparse>(instance).x == 1.0f);
		CHECK(wld.get<PositionSparse>(instance).y == 2.0f);
		CHECK(wld.get<PositionSparse>(instance).z == 3.0f);
	}
}

TEST_CASE("Query Filter - no systems") {
	TestWorld twld;
	ecs::Query q = wld.query().all<Position>().changed<Position>();

	auto e = wld.add();
	wld.add<Position>(e);
	wld.add<Acceleration>(e);

	// System-less filters
	{
		uint32_t cnt = 0;
		q.each([&]([[maybe_unused]] const Position& a) {
			++cnt;
		});
		CHECK(cnt == 1); // first run always happens
	}
	{
		uint32_t cnt = 0;
		q.each([&]([[maybe_unused]] const Position& a) {
			++cnt;
		});
		CHECK(cnt == 0); // no change of position so this shouldn't run
	}
	{
		wld.set<Position>(e) = {};
	}
	{
		uint32_t cnt = 0;
		q.each([&]([[maybe_unused]] const Position& a) {
			++cnt;
		});
		CHECK(cnt == 1);
	}
	{
		uint32_t cnt = 0;
		q.each([&]([[maybe_unused]] const Position& a) {
			++cnt;
		});
		CHECK(cnt == 0);
	}
	{
		wld.sset<Position>(e) = {};
	}
	{
		uint32_t cnt = 0;
		q.each([&]([[maybe_unused]] const Position& a) {
			++cnt;
		});
		CHECK(cnt == 0);
	}
	{
		auto* ch = wld.get_chunk(e);
		auto p = ch->sview_mut<Position>();
		p[0] = {};
	}
	{
		uint32_t cnt = 0;
		q.each([&]([[maybe_unused]] const Position& a) {
			++cnt;
		});
		CHECK(cnt == 0); // no new change since the last time
	}
	{
		wld.set<Acceleration>(e) = {4, 5, 6};
	}
	{
		uint32_t cnt = 0;
		q.each([&]([[maybe_unused]] const Position& a) {
			++cnt;
		});
		CHECK(cnt == 0); // changing an unrelated component must not trigger changed<Position>
	}
	auto e2 = wld.copy(e);
	(void)e2;
	{
		uint32_t cnt = 0;
		q.each([&]([[maybe_unused]] const Position& a) {
			++cnt;
		});
		CHECK(cnt == 2); // adding an entity triggers the change
	}
	{
		uint32_t cnt = 0;
		q.each([&]([[maybe_unused]] const Position& a) {
			++cnt;
		});
		CHECK(cnt == 0); // no new change since the last time
	}
}

TEST_CASE("Query Filter - changed query survives removal, deletion, and row recreation") {
	TestWorld twld;
	struct Marker {};
	struct Value {
		int value;
	};

	const auto entity = wld.add();
	wld.add<Marker>(entity);
	wld.add<Value>(entity, {1});

	auto query = wld.query().all<Marker>().all<Value>().changed<Value>();
	expect_changed_consume_exact(query, {entity});

	wld.del<Value>(entity);
	expect_changed_consume_exact(query, {});

	wld.add<Value>(entity, {2});
	expect_changed_consume_exact(query, {entity});

	wld.del(entity);
	wld.update();
	expect_changed_consume_exact(query, {});

	const auto replacement = wld.add();
	wld.add<Marker>(replacement);
	wld.add<Value>(replacement, {3});
	expect_changed_consume_exact(query, {replacement});

	ecs::CommandBufferST commandBuffer(wld);
	commandBuffer.set<Value>(replacement, {4});
	commandBuffer.commit();
	expect_changed_consume_exact(query, {replacement});
}
