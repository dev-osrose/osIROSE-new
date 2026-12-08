#include "gtest/gtest.h"

#include "combat/damage.h"

#include <deque>
#include <stdexcept>

// Between players a weapon or magic skill scales with the defender's level
// over the attacker's as a float, as the original server
// (SHO_GS_LIB/Common/Calculation.cpp:686, 711); the client divides them as
// integers.

using namespace Battle;

namespace {
// Rolls in order; each is 1 + RANDOM(n), so in 1..n.
Roll script(std::deque<int32_t> rolls) {
  return [rolls = std::move(rolls)](int32_t n) mutable {
    if (rolls.empty()) throw std::logic_error("more rolls than scripted");
    const auto value = rolls.front();
    rolls.pop_front();
    if (value < 1 || value > n) throw std::logic_error("scripted roll out of range");
    return value;
  };
}

Fighter caster() {
  Fighter f;
  f.is_user = true;
  f.level = 30;
  f.stats = {100, 120, 40, 30, 20, 30, false};
  f.max_hp = 900;
  f.intelligence = 50;
  f.sense = 40;
  return f;
}

// A player with the skill tests' monster defences at `level`, too healthy
// for the cap.
Fighter player_at(int32_t level) {
  Fighter f;
  f.is_user = true;
  f.level = level;
  f.stats = {50, 60, 30, 20, 10, 16, false};
  f.max_hp = 100'000;
  f.intelligence = 20;
  f.sense = 20;
  return f;
}

constexpr uint16_t weapon = 1, magic = 2;

uint32_t weapon_skill(int32_t level) {
  return skill_strike(caster(), player_at(level), weapon, 150, script({30, 35, 50})).damage;
}
}  // namespace

TEST(PvpSkillDamage, AWeaponSkillOnAPlayerScalesWithTheLevelRatioAsAFloat) {
  // Level 30 on 20: success int(60 * 159 / 110) = 86, ratio 2/3:
  // 1.5 * 0.667 * 100 * 28.58 * 300 / 87 / 126 = 78.2 (ratio 0: no damage).
  EXPECT_EQ(78u, weapon_skill(20));
  // Equal: success 72, 1.5 * 100 * 28.16 * 300 / 87 / 126 = 115.6.
  EXPECT_EQ(115u, weapon_skill(30));
  // On 45: success 50, ratio 1.5: 169.3 (ratio 1: 112).
  EXPECT_EQ(169u, weapon_skill(45));
}

TEST(PvpSkillDamage, AMagicSkillOnAPlayerScalesWithTheLevelRatioAsAFloat) {
  // On 45: success int(40 * 159.4 / 110) = 57, ratio 1.5:
  // 1.5 * 1.5 * 100 * 26.71 * 300 / 76 / 120 = 197.7 (ratio 1: 131).
  EXPECT_EQ(197u, skill_strike(caster(), player_at(45), magic, 150, script({25, 35, 50})).damage);
}
