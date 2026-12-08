#include "gtest/gtest.h"

#include "combat/damage.h"

#include <vector>

// Between players the defender's level over the attacker's scales the
// attack, as the original server (Taiwan branch, SHO_GS_LIB/Common/
// Calculation.cpp): a float ratio for weapons (lines 491, 527) and magic
// criticals (582); a normal magic hit divides the levels as integers (619,
// the 2005-08-12 fix of the client's D_LV - A_LV).

using namespace Battle;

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

// A player of `level`, with the other damage tests' player stats.
Fighter at(int32_t level) {
  Fighter f;
  f.is_user = true;
  f.level = level;
  f.stats = {30, 50, 25, 15, 5, 20, false};
  f.max_hp = 300;
  return f;
}

Fighter mage(int32_t level) {
  auto f = at(level);
  f.stats.magic = true;
  return f;
}

// Success 50; the critical roll scripted: 0 is critical, 99 is not.
uint32_t weapon(const Fighter& a, const Fighter& d, int32_t roll) {
  return basic_hit(a, d, 50, scripted({roll})).damage;
}

uint32_t spell(const Fighter& a, const Fighter& d, int32_t roll) {
  return magic_hit(a, d, 50, scripted({roll})).damage;
}
}  // namespace

TEST(PvpDamage, AWeaponHitScalesWithTheLevelRatioAsAFloat) {
  // 30 * ratio * 27.5 * 179 / 79.5 / 126: 14.74 at equal levels.
  // A target half the level: 7 (the integer ratio 0 gave the floor, 5).
  EXPECT_EQ(7u, weapon(at(20), at(10), 99));
  EXPECT_EQ(14u, weapon(at(10), at(10), 99));
  // Half again the level: 22 (the integer ratio 1 gave 14).
  EXPECT_EQ(22u, weapon(at(10), at(15), 99));
}

TEST(PvpDamage, AWeaponCriticalScalesWithTheLevelRatioAsAFloat) {
  // 30 * ratio * 31.5 * 227 / 79 / 85: 31.95 at equal levels.
  // Half the level: 15 (the integer ratio 0 gave the floor, 10).
  EXPECT_EQ(15u, weapon(at(20), at(10), 0));
  EXPECT_EQ(31u, weapon(at(10), at(10), 0));
  // Half again: 47 (was 31).
  EXPECT_EQ(47u, weapon(at(10), at(15), 0));
}

TEST(PvpDamage, AMagicCriticalScalesWithTheLevelRatioAsAFloat) {
  // 30 * ratio * 27.5 * 227 / 68 / 90: 30.6 at equal levels.
  // Half the level: 15 (was the floor, 10).
  EXPECT_EQ(15u, spell(mage(20), at(10), 0));
  EXPECT_EQ(30u, spell(mage(10), at(10), 0));
  // Half again: 45 (was 30).
  EXPECT_EQ(45u, spell(mage(10), at(15), 0));
}

TEST(PvpDamage, ANormalMagicHitDividesTheLevelsWhereTheClientSubtracted) {
  // 30 * (D_LV / A_LV) * 26.5 * 179 / 68.5 / 120: 17.31 per whole ratio.
  // The client's D_LV - A_LV was negative here and zero at equal levels,
  // the floor of 5 both times, and 10 times the hit at 10 levels above
  // (capped at a quarter of the target's health, 75).
  EXPECT_EQ(5u, spell(mage(20), at(10), 99));
  EXPECT_EQ(17u, spell(mage(10), at(10), 99));
  EXPECT_EQ(34u, spell(mage(10), at(20), 99));
}

TEST(PvpDamage, AMonsterIsNotScaled) {
  // A level 20 player on a level 10 monster: the plain formula, 30 * 27.5 *
  // 179 / 79.5 / 145 = 12.8.
  auto monster = at(10);
  monster.is_user = false;
  EXPECT_EQ(12u, weapon(at(20), monster, 99));
}
