#include "gtest/gtest.h"

#include "combat/battle_stats.h"
#include "combat/experience.h"
#include "components/combat.h"
#include "components/mob.h"
#include "kit/test_kit.h"
#include "srv_levelup.h"
#include "srv_set_exp.h"

// Experience: what a kill gives (CCal::Get_EXP) and how it turns into levels
// (the original server's classUSER::Add_EXP, which the client mirrors). The
// numbers are at the original's rates.

using Battle::Progress;

namespace {
Battle::Fighter bean() {
  Battle::Fighter f;
  f.level = 2;
  f.max_hp = 30;
  return f;
}

Progress at(uint16_t level, uint64_t xp) {
  Progress p;
  p.level = level;
  p.xp = xp;
  return p;
}

template <typename Packet>
std::vector<std::pair<Outbox::To, const Packet*>> sent(EntitySystem& es) {
  std::vector<std::pair<Outbox::To, const Packet*>> found;
  for (const auto& m : es.registry().ctx<Outbox>().messages) {
    if (const auto* p = dynamic_cast<const Packet*>(m.packet.get())) found.emplace_back(m.to, p);
  }
  return found;
}

// A level 2 monster with 30 HP, hit by the given players for the given damage.
Entity monster(EntitySystem& es, std::vector<std::pair<Entity, int32_t>> hitters) {
  auto& registry = es.registry();
  const auto entity = registry.create();
  Component::BasicInfo info{};
  info.id = 500;
  registry.emplace<Component::BasicInfo>(entity, info);
  registry.emplace<Component::Mob>(entity);
  registry.emplace<Component::Level>(entity).level = 2;
  registry.emplace<Component::Life>(entity, 0, 30);
  registry.emplace<Component::Position>(entity, 520000.f, 520000.f, uint16_t{0}, uint16_t{1}, uint16_t{1});
  auto& combat = registry.emplace<Component::Combat>(entity);
  for (const auto& [who, damage] : hitters) {
    combat.damage_log_.emplace_back(0, registry.get<Component::BasicInfo>(who).id, damage);
  }
  return entity;
}
}  // namespace

TEST(Experience, AKillIsWorthMoreForMoreDamageAndLessWhenOutlevelled) {
  // (5 * 6) * (30 + 2 + 30) * 100 / 30 / 370 = 16.75
  EXPECT_EQ(16u, Battle::kill_exp(1, bean(), 6, 30));
  // Damage over 115 % of health counts as 115 %.
  EXPECT_EQ(Battle::kill_exp(1, bean(), 6, 34), Battle::kill_exp(1, bean(), 6, 1000));
  // Six levels above: / (6 + 3) / 60.
  EXPECT_EQ(11u, Battle::kill_exp(8, bean(), 6, 30));
  // Twenty levels above: / 23 / 180 = 1.5.
  EXPECT_EQ(1u, Battle::kill_exp(22, bean(), 6, 30));
  // A monster without health gives the minimum.
  EXPECT_EQ(1u, Battle::kill_exp(1, Battle::Fighter{}, 6, 30));
}

TEST(Experience, BelowTheNextLevelItOnlyAddsUp) {
  const GameData data;
  auto p = at(1, 100);
  EXPECT_EQ(0, Battle::gain_exp(p, 50, data));
  EXPECT_EQ(1, p.level);
  EXPECT_EQ(150u, p.xp);
  EXPECT_EQ(0u, p.stat_points);
  // (50 + 100) / 7 = 21, * 100 / 80 = 26.25
  EXPECT_EQ(26, p.stamina);
}

TEST(Experience, EnoughRaisesSeveralLevelsAndKeepsTheRest) {
  const GameData data;
  // Level 1 needs 184, level 2 needs (5)(7)(12) * 0.7 = 294.
  auto p = at(1, 0);
  EXPECT_EQ(2, Battle::gain_exp(p, 184 + 294 + 5, data));
  EXPECT_EQ(3, p.level);
  EXPECT_EQ(5u, p.xp);
  // (short)(2 * 0.8) + 10 = 11, then (short)(3 * 0.8) + 10 = 12.
  EXPECT_EQ(23u, p.stat_points);
}

TEST(Experience, SomeLevelsGiveSkillPoints) {
  GameData data;
  data.skill_points = {{2, 3}, {4, 1}};
  auto p = at(1, 0);
  Battle::gain_exp(p, 184 + 294 + 5, data);
  EXPECT_EQ(3, p.level);
  EXPECT_EQ(3u, p.skill_points);
}

TEST(Experience, TheDeathPenaltyHasToBeEarnedBackFirst) {
  const GameData data;
  auto p = at(1, 0);
  p.penalty_xp = 100;
  EXPECT_EQ(0, Battle::gain_exp(p, 184, data));
  EXPECT_EQ(1, Battle::gain_exp(p, 100, data));
  EXPECT_EQ(0u, p.xp);
  EXPECT_EQ(0u, p.penalty_xp);
}

TEST(Experience, StaminaAndLevelStopAtTheirCaps) {
  const GameData data;
  auto p = at(Battle::max_level, 0);
  p.stamina = 4990;
  Battle::gain_exp(p, Battle::need_raw_exp(Battle::max_level) * 2 + 7, data);
  EXPECT_EQ(Battle::max_level, p.level);
  EXPECT_EQ(Battle::max_stamina, p.stamina);
  EXPECT_EQ(7u, p.xp);
}

TEST(Experience, AKillPaysEachHitterOnTheMapForItsDamage) {
  auto es = TestKit::entity_system();
  auto& registry = es->registry();
  const auto me = TestKit::character(*es, 1);
  registry.get<Component::Level>(me).level = 1;
  const auto there = TestKit::character(*es, 2);
  registry.get<Component::Position>(there).map = 2;  // went elsewhere since
  const auto dead = TestKit::character(*es, 3);
  registry.get<Component::Life>(dead).hp = 0;
  const auto mob = monster(*es, {{me, 30}, {there, 30}, {dead, 30}});
  Battle::share_kill_exp(*es, mob, 6);
  EXPECT_EQ(16u, registry.get<Component::Level>(me).xp);
  EXPECT_EQ(0u, registry.get<Component::Level>(there).xp);
  EXPECT_EQ(0u, registry.get<Component::Level>(dead).xp);
  const auto told = sent<RoseCommon::Packet::SrvSetExp>(*es);
  ASSERT_EQ(1u, told.size());
  EXPECT_EQ(Outbox::To::Entity, told[0].first);
  EXPECT_EQ(16, told[0].second->get_exp());
  EXPECT_EQ(500, told[0].second->get_source_id());
}

TEST(Experience, ALevelUpFillsHealthAndIsShownAround) {
  auto es = TestKit::entity_system();
  auto& registry = es->registry();
  const auto me = TestKit::character(*es, 1);
  registry.get<Component::Level>(me).level = 1;
  registry.get<Component::Level>(me).xp = 180;
  registry.get<Component::Life>(me).hp = 1;
  Battle::earn(*es, me, 16, 500);
  EXPECT_EQ(2, registry.get<Component::Level>(me).level);
  EXPECT_EQ(12u, registry.get<Component::Level>(me).xp);
  const auto& life = registry.get<Component::Life>(me);
  EXPECT_EQ(Battle::max_hp(registry, me), life.maxHp);
  EXPECT_EQ(life.maxHp, life.hp);
  const auto shown = sent<RoseCommon::Packet::SrvLevelup>(*es);
  ASSERT_EQ(1u, shown.size());
  EXPECT_EQ(Outbox::To::Nearby, shown[0].first);
  EXPECT_EQ(2, shown[0].second->get_level());
  // 10 from the character kit and (short)(2 * 0.8) + 10.
  EXPECT_EQ(21u, registry.get<Component::BasicInfo>(me).statPoints);
}
