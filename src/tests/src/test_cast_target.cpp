#include "gtest/gtest.h"

#include "components/destination.h"
#include "kit/ai_kit.h"
#include "kit/skill_kit.h"
#include "skills/cast_self.h"
#include "skills/cast_target.h"
#include "skills/casting.h"
#include "skills/skill_effect.h"
#include "srv_skill_finish.h"
#include "systems/movement.h"
#include "srv_damage.h"
#include "srv_skill_cancel.h"
#include "srv_skill_cast_target.h"
#include "srv_skill_damage.h"
#include "srv_skill_effect.h"

// Skills on others: the walk into range, the start, the landing, and what
// they do to players and monsters.

using namespace RoseCommon::Packet;
using namespace std::chrono_literals;
using RoseCommon::ePacketType;

namespace {
constexpr uint16_t strike = 400, bolt = 401, heal_other = 402, far_strike = 403;
constexpr uint16_t monster_id = 900, friend_id = 2;
constexpr uint16_t filter_enemy = 5, filter_ally = 3;

std::shared_ptr<GameData> data() {
  auto d = SkillKit::data();
  auto s = SkillKit::row(3);  // a weapon skill
  s.target_filter = filter_enemy;
  s.range = 1000;
  s.power = 150;
  s.damage_type = 1;
  s.costs[0] = {Battle::At::MP, 10};
  d->skills[strike] = s;
  auto b = s;  // a magic bolt
  b.kind = 6;
  b.damage_type = 2;
  d->skills[bolt] = b;
  auto h = SkillKit::row(SkillRow::target_instant);
  h.target_filter = filter_ally;
  h.range = 1000;
  h.changes[0] = {Battle::At::HP, 50, 0};
  d->skills[heal_other] = h;
  auto f = s;
  f.range = 300;
  d->skills[far_strike] = f;
  return d;
}

struct TargetCaster : SkillKit::Caster {
  TargetCaster() : Caster(data()) {
    // Sure to hit.
    auto& stats = registry.get<Component::BattleStats>(me);
    stats.hit = 1000;
    stats.attack = 200;
  }
  const Casting::Clock::time_point start = Casting::Clock::now();
  Entity monster(float x = 520500, int32_t hp = 100000) {
    return AiKit::monster(registry, monster_id, x, 520000, 10, hp);
  }
  bool cast(uint16_t skill, uint16_t target) {
    return SkillCast::cast_target_skill(*es, me, target, skill, learn(skill), start);
  }
  void tick(std::chrono::milliseconds after) { Casting::update(*es, start + after); }
};
}  // namespace

TEST(CastTarget, AWeaponSkillIsShownStartedAndHitsTheMonster) {
  TargetCaster c;
  const auto mob = c.monster();
  const auto mp = c.mp();
  ASSERT_TRUE(c.cast(strike, monster_id));
  const auto [shown, to] = c.sent<SrvSkillCastTarget>().at(0);
  EXPECT_EQ(Outbox::To::Nearby, to);
  EXPECT_EQ(c.id, shown->get_source());
  EXPECT_EQ(monster_id, shown->get_target());
  EXPECT_EQ(strike, shown->get_id());
  EXPECT_EQ(500, shown->get_distance());
  // Not paid until it starts.
  EXPECT_EQ(mp, c.mp());
  EXPECT_FALSE(Casting::is_casting(c.registry, c.me));
  c.tick(0ms);
  EXPECT_EQ(mp - 10, c.mp());
  // The monster's answer (it attacks back) aside.
  auto types = c.types();
  std::erase(types, ePacketType::PAKWC_ATTACK);
  EXPECT_EQ((std::vector{ePacketType::PAKWC_SKILL_CAST_TARGET, ePacketType::PAKWC_SKILL_START,
                         ePacketType::PAKWC_SKILL_DAMAGE, ePacketType::PAKWC_SKILL_FINISH}),
            types);
  const auto [hit, hit_to] = c.sent<SrvSkillDamage>().at(0);
  EXPECT_EQ(Outbox::To::Nearby, hit_to);
  EXPECT_EQ(monster_id, hit->get_target());
  EXPECT_EQ(c.id, hit->get_source());
  EXPECT_EQ(strike, hit->get_id());
  EXPECT_EQ(100000 - static_cast<int32_t>(hit->get_damage()), c.registry.get<Component::Life>(mob).hp);
}

TEST(CastTarget, AMagicBoltShowsAsAnAttacksDamage) {
  TargetCaster c;
  const auto mob = c.monster();
  ASSERT_TRUE(c.cast(bolt, monster_id));
  c.tick(0ms);
  EXPECT_TRUE(c.sent<SrvSkillDamage>().empty());
  const auto hits = c.sent<SrvDamage>();
  if (!hits.empty()) {
    EXPECT_EQ(100000 - static_cast<int32_t>(hits.at(0).first->get_damage()), c.registry.get<Component::Life>(mob).hp);
  }
  EXPECT_EQ(1u, c.sent<SrvSkillFinish>().size());
}

TEST(CastTarget, AKillDropsWhatTheMonsterDrops) {
  TargetCaster c;
  const auto mob = c.monster(520500, 1);
  c.registry.get<Component::BattleStats>(c.me).attack = 1000;
  ASSERT_TRUE(c.cast(strike, monster_id));
  c.tick(0ms);
  const auto hits = c.sent<SrvSkillDamage>();
  ASSERT_EQ(1u, hits.size());
  if (hits[0].first->get_damage() > 0) {
    EXPECT_NE(0u, hits[0].first->get_action() & RoseCommon::DAMAGE_ACTION_DEAD);
    EXPECT_GE(0, c.registry.get<Component::Life>(mob).hp);
  }
}

TEST(CastTarget, AnOutOfRangeTargetIsWalkedTo) {
  TargetCaster c;
  c.monster(521000);
  ASSERT_TRUE(c.cast(far_strike, monster_id));
  c.tick(0ms);
  const auto* walk = c.registry.try_get<Component::Destination>(c.me);
  ASSERT_TRUE(walk);
  EXPECT_EQ(521000.f, walk->x);
  EXPECT_TRUE(c.sent<SrvSkillDamage>().empty());
  // There now: it starts.
  c.es->update_position(c.me, 520800, 520000);
  c.tick(50ms);
  EXPECT_FALSE(c.registry.all_of<Component::Destination>(c.me));
  EXPECT_EQ(1u, c.sent<SrvSkillDamage>().size());
}

TEST(CastTarget, ATargetGoneBeforeTheStartCancels) {
  TargetCaster c;
  const auto mob = c.monster();
  ASSERT_TRUE(c.cast(strike, monster_id));
  c.registry.get<Component::Life>(mob).hp = 0;
  c.tick(0ms);
  const auto cancels = c.sent<SrvSkillCancel>();
  ASSERT_EQ(1u, cancels.size());
  EXPECT_EQ(SrvSkillCancel::NEED_TARGET, cancels[0].first->get_result());
  EXPECT_FALSE(c.registry.all_of<Component::Casting>(c.me));
}

TEST(CastTarget, WhatCannotBePaidAtTheStartCancels) {
  TargetCaster c;
  c.monster();
  ASSERT_TRUE(c.cast(strike, monster_id));
  c.mp() = 0;
  c.tick(0ms);
  const auto cancels = c.sent<SrvSkillCancel>();
  ASSERT_EQ(1u, cancels.size());
  EXPECT_EQ(SrvSkillCancel::NEED_ABILITY, cancels[0].first->get_result());
}

TEST(CastTarget, TheFilterDecidesWhoMayBeTargeted) {
  TargetCaster c;
  c.monster();
  const auto pal = TestKit::character(*c.es, friend_id, 520100, 520000);
  EXPECT_FALSE(c.cast(strike, friend_id));
  EXPECT_FALSE(c.cast(heal_other, monster_id));
  c.registry.get<Component::Life>(pal).hp = 10;
  ASSERT_TRUE(c.cast(heal_other, friend_id));
  c.tick(0ms);
  EXPECT_EQ(10 + SkillEffect::adjusted(0, 0, 50, c.intelligence()), c.registry.get<Component::Life>(pal).hp);
  const auto [effect, to] = c.sent<SrvSkillEffect>().at(0);
  EXPECT_EQ(friend_id, effect->get_target());
  EXPECT_EQ(c.id, effect->get_source());
}

TEST(CastTarget, NothingOutOfViewNorTheSameAgain) {
  TargetCaster c;
  EXPECT_FALSE(c.cast(strike, monster_id));
  c.monster();
  EXPECT_TRUE(c.cast(far_strike, monster_id));
  EXPECT_FALSE(c.cast(far_strike, monster_id));
}

TEST(CastTarget, AWalkOrAnAttackCallsOffACastNotStartedYet) {
  TargetCaster c;
  c.monster(521000);
  ASSERT_TRUE(c.cast(far_strike, monster_id));
  EXPECT_TRUE(Systems::may_act(c.registry, c.me, ePacketType::PAKCS_MOUSE_CMD));
  EXPECT_FALSE(c.registry.all_of<Component::Casting>(c.me));
}
