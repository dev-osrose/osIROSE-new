#include "gtest/gtest.h"

#include "combat/combat.h"
#include "combat/damage.h"
#include "components/basic_info.h"
#include "components/battle_stats.h"
#include "components/client.h"
#include "components/combat.h"
#include "components/computed_values.h"
#include "components/level.h"
#include "components/life.h"
#include "components/mob.h"
#include "components/position.h"
#include "components/swing.h"
#include "components/target.h"
#include "dataconsts.h"
#include "kit/test_kit.h"

#include <random>
#include <vector>

// A basic attack's damage, hit and critical (the client's CCal, Taiwan
// branches). Expected values are worked out by hand from the formulas, roll
// by roll, so a change in evaluation order or rounding
// shows up.

namespace {
// Hands out fixed RANDOM(n) results (0 based) in order, as the game's
// 1 + RANDOM(n).
Battle::Roll scripted(std::vector<int32_t> rolls) {
  return [rolls, next = size_t{0}](int32_t n) mutable {
    EXPECT_LT(next, rolls.size()) << "more rolls than scripted";
    const auto value = next < rolls.size() ? rolls[next++] : 0;
    EXPECT_LT(value, n) << "scripted " << value << " for RANDOM(" << n << ")";
    return value + 1;
  };
}

Battle::Fighter player() {
  Battle::Fighter f;
  f.is_user = true;
  f.level = 10;
  f.stats = {30, 50, 25, 15, 5, 20, false};
  f.max_hp = 300;
  return f;
}

Battle::Fighter mob() {
  Battle::Fighter f;
  f.is_user = false;
  f.level = 8;
  f.stats = {30, 40, 25, 11, 5, 6, false};
  f.max_hp = 300;
  return f;
}
}  // namespace

TEST(Damage, APlayerHitsAMonsterWithTheNormalFormula) {
  // Success: (int)(20 - 8.8 + 25) = 36, then (int)(36 * 87.35 / 80) = 39.
  // Critical roll: (int)(28 - (20 / 18) * 20) + 50 = 55, not critical.
  // Damage: 30 * 27.17 * 179 / 79.5 / 145 = 12.66.
  const auto hit = Battle::strike(player(), mob(), scripted({24, 29, 49}));
  EXPECT_EQ(12u, hit.damage);
  EXPECT_EQ(0u, hit.action);
}

TEST(Damage, ALowCriticalRollIsACriticalHitThatStaggers) {
  // Critical roll 5 + 10 = 15 < 20; hit rate (28 - 15) * 50 / 30 = 21.
  // Damage: 30 * 30.95 * 227 / 79 / 85 = 31.39.
  const auto hit = Battle::strike(player(), mob(), scripted({24, 29, 9}));
  EXPECT_EQ(31u, hit.damage);
  EXPECT_EQ(RoseCommon::DAMAGE_ACTION_CRITICAL | RoseCommon::DAMAGE_ACTION_HIT, hit.action);
}

TEST(Damage, AMuchStrongerMonsterIsMissedUnlessLuckIsGreat) {
  auto strong = mob();
  strong.level = 50;
  // Success (int)(20 - 55 + 25) <= 0; luck 50 - 24 = 26 < 94.
  const auto missed = Battle::strike(player(), strong, scripted({24, 29, 49}));
  EXPECT_TRUE(missed.missed());
  EXPECT_EQ(0u, missed.action);

  auto veteran = player();
  veteran.level = 60;
  auto deep = mob();
  deep.level = 54;
  // Success (int)(70 - 59.4 + 1) = 11, rate (int)(11 * 68.35 / 80) = 9 < 20,
  // so luck decides: 100 + 3.6 lands.
  EXPECT_FALSE(Battle::strike(veteran, deep, scripted({0, 0, 99, 99})).missed());
}

TEST(Damage, DamageNeverFallsBelowTheFloor) {
  auto armoured = mob();
  armoured.stats.defence = 1000;
  EXPECT_EQ(5u, Battle::strike(player(), armoured, scripted({24, 29, 49})).damage);
}

TEST(Damage, BetweenPlayersAHitTakesAtMostAQuarterOfFullHealth) {
  auto defender = player();
  defender.max_hp = 40;
  // Success 90 - 40 + 10 = 60; damage 14.9, capped at 40 * 0.25 = 10.
  const auto hit = Battle::strike(player(), defender, scripted({9, 49}));
  EXPECT_EQ(10u, hit.damage);
  EXPECT_EQ(0u, hit.action);
}

TEST(Damage, ACastingMonsterUsesTheMagicFormula) {
  auto caster = mob();
  caster.level = 12;
  caster.stats.critical = 9;
  caster.stats.magic = true;
  auto target = player();
  target.stats.avoid = 20;
  // Success (int)(138 - 1.5 * 75 + 10) = 35; critical (150 + 42) * 16 / 79 = 38.
  // Damage 30 * 26.05 * 179 / 74.5 / 120 = 15.65.
  const auto hit = Battle::strike(caster, target, scripted({9, 49}));
  EXPECT_EQ(15u, hit.damage);
  EXPECT_EQ(0u, hit.action);
}

TEST(Damage, ZeroStatsDoNotDivideByZero) {
  std::mt19937 engine(3);
  const Battle::Roll dice = [&engine](int32_t n) { return std::uniform_int_distribution<int32_t>(1, n)(engine); };
  const Battle::Fighter nothing{};
  for (int i = 0; i < 100; ++i) {
    EXPECT_LE(Battle::strike(nothing, nothing, dice).damage, RoseCommon::MAX_DAMAGE);
  }
}

TEST(Damage, AFighterIsReadFromItsComponents) {
  auto registry = TestKit::registry();
  const auto me = TestKit::player(registry);
  registry.emplace<Component::Client>(me);
  registry.emplace<Component::Level>(me).level = 12;
  registry.emplace<Component::Life>(me, 100, 250);
  registry.emplace<Component::BattleStats>(me).attack = 44;
  const auto f = Battle::fighter(registry, me);
  EXPECT_TRUE(f.is_user);
  EXPECT_EQ(12, f.level);
  EXPECT_EQ(250, f.max_hp);
  EXPECT_EQ(44, f.stats.attack);

  // A monster has no client; one without stats fights with none.
  const auto monster = registry.create();
  registry.emplace<Component::Level>(monster).level = 3;
  registry.emplace<Component::Life>(monster, 10, 10);
  const auto m = Battle::fighter(registry, monster);
  EXPECT_FALSE(m.is_user);
  EXPECT_EQ(0, m.stats.attack);
  // Its INT and sense are its level (CObjMOB::Get_INT).
  EXPECT_EQ(3, m.intelligence);
  EXPECT_EQ(3, m.sense);
}

// The attack loop hits with the formulas: a weak attacker against armour
// does 5 to 14 (the floor, or a critical), never the old flat 50.
TEST(Damage, TheAttackLoopHitsWithTheFormulas) {
  auto es = TestKit::entity_system();
  auto& registry = es->registry();
  const auto me = TestKit::character(*es, 1);
  auto& mine = registry.emplace<Component::BattleStats>(me);
  mine.attack = 10;
  mine.hit = 500;  // never a poor attempt
  for (int swing = 0; swing < 50; ++swing) {
    const auto monster = registry.create();
    Component::BasicInfo info{};
    info.id = static_cast<uint16_t>(100 + swing);
    info.teamId = Teams::monster;  // as create_mob
    registry.emplace<Component::BasicInfo>(monster, info);
    registry.emplace<Component::Mob>(monster);
    registry.emplace<Component::Level>(monster).level = 8;
    registry.emplace<Component::Life>(monster, 300, 300);
    registry.emplace<Component::Position>(monster, 520100.f, 520000.f, uint16_t{0}, uint16_t{1}, uint16_t{1});
    registry.emplace<Component::BattleStats>(monster).defence = 25;
    registry.emplace_or_replace<Component::Target>(me, monster);
    registry.emplace_or_replace<Component::Swing>(me);  // ready to swing
    Combat::update(*es, me, 0);
    ASSERT_TRUE(registry.all_of<Component::Combat>(monster));
    const auto& queued = registry.get<Component::Combat>(monster).damage_;
    ASSERT_EQ(1u, queued.size());
    EXPECT_GE(queued[0].value_, 5);
    EXPECT_LE(queued[0].value_, 14);
  }
}
