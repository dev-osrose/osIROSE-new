#include "gtest/gtest.h"

#include "combat/damage.h"
#include "dataconsts.h"

#include <vector>

// A monster's critical roll: RAN(1..100), as the original server's
// CCal::Get_CriSuccessRATE (SHO_GS_LIB/Common/Calculation.cpp:467), whatever
// its level and critical stat.

using namespace Battle;
using RoseCommon::DAMAGE_ACTION_CRITICAL;
using RoseCommon::DAMAGE_ACTION_HIT;

namespace {
// Fixed RANDOM(n) results (0 based), handed out as the game's 1 + RANDOM(n).
Roll scripted(std::vector<int32_t> rolls) {
  return [rolls, next = size_t{0}](int32_t n) mutable {
    EXPECT_LT(next, rolls.size()) << "more rolls than scripted";
    const auto value = next < rolls.size() ? rolls[next++] : 0;
    EXPECT_LT(value, n) << "scripted " << value << " for RANDOM(" << n << ")";
    return value + 1;
  };
}

Fighter player() {
  Fighter f;
  f.is_user = true;
  f.level = 10;
  f.stats = {30, 50, 25, 15, 5, 20, false};
  f.max_hp = 300;
  return f;
}

// A monster of `level` with the other damage tests' monster stats, but its
// critical stat and kind.
Fighter monster(int32_t level, int32_t critical, bool magic = false) {
  Fighter f;
  f.level = level;
  f.stats = {30, 40, 25, 11, 5, critical, magic};
  f.max_hp = 300;
  return f;
}

// A level 4 monster without a critical stat, as a Jelly Bean.
Fighter bean() {
  auto f = monster(4, 0);
  f.stats.attack = 4;
  f.stats.hit = 59;
  return f;
}

// How many of the 100 critical rolls make `attacker`'s hit on player()
// critical, the success roll fixed.
int criticals_of(const Fighter& attacker) {
  int count = 0;
  for (int32_t roll = 0; roll < 100; ++roll) {
    if (strike(attacker, player(), scripted({0, roll})).action & DAMAGE_ACTION_CRITICAL) ++count;
  }
  return count;
}
}  // namespace

TEST(MonsterCriticals, AMonstersLowestRollIsACriticalHit) {
  // Success (int)(138 - 64 / 59 * 75 + 1) = 57; critical roll 1 < 20.
  // Damage 4 * 31.85 * 164.6 / 79 / 85 = 3.1, raised to the floor of 10;
  // hit rate (28 - 1) * 24 / 30 = 21 staggers.
  const auto hit = strike(bean(), player(), scripted({0, 0}));
  EXPECT_EQ(10u, hit.damage);
  EXPECT_EQ(DAMAGE_ACTION_CRITICAL | DAMAGE_ACTION_HIT, hit.action);
}

TEST(MonsterCriticals, NineteenRollsInAHundredAreCriticalForAnyMonster) {
  EXPECT_EQ(19, criticals_of(bean()));
  EXPECT_EQ(19, criticals_of(monster(80, 120)));
}

TEST(MonsterCriticals, ACastingMonsterRollsTheSame) { EXPECT_EQ(19, criticals_of(monster(12, 9, true))); }

TEST(MonsterCriticals, APlayerKeepsTheCriticalFormulaOfTheClient) {
  // Level 10 with critical 20: (int)(28 - 20 / 18 * 20) = 5, so rolls
  // 1-14 are critical.
  EXPECT_EQ(14, criticals_of(player()));
  // Magic: (3 * roll + 40) * 16 / 90 < 20 for rolls 1-24.
  auto mage = player();
  mage.stats.magic = true;
  EXPECT_EQ(24, criticals_of(mage));
}
