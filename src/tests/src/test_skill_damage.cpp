#include "gtest/gtest.h"

#include "combat/damage.h"
#include "dataconsts.h"

#include <deque>
#include <stdexcept>

// Skill damage worked out by hand from the client's Get_SkillDAMAGE (Taiwan
// branches), roll by roll.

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

Fighter mob() {
  Fighter f;
  f.level = 20;
  f.stats = {50, 60, 30, 20, 10, 16, false};
  f.max_hp = 2000;
  f.intelligence = 20;
  f.sense = 20;
  return f;
}

constexpr uint16_t normal = 0, weapon = 1, magic = 2, bare_hands = 3;
}  // namespace

TEST(SkillDamage, AWeaponSkill) {
  // success int(60 × 159 / 110) = 86; 1.5 × 100 × 28.58 × 300 / 87 / 126.
  const auto s = skill_strike(caster(), mob(), weapon, 150, script({30, 35, 50}));
  EXPECT_EQ(117u, s.damage);
  EXPECT_EQ(static_cast<uint32_t>(RoseCommon::DAMAGE_ACTION_HIT), s.action);
}

TEST(SkillDamage, AWeaponSkillUnder20SuccessMisses) {
  auto low = caster();
  low.level = 10;
  auto high = mob();
  high.level = 40;
  EXPECT_TRUE(skill_strike(low, high, weapon, 150, script({1, 1})).missed());
}

TEST(SkillDamage, AMagicSkill) {
  // success int(65 × 159.4 / 110) = 94; 1.5 × 100 × 27.82 × 300 / 76 / 120.
  EXPECT_EQ(137u, skill_strike(caster(), mob(), magic, 150, script({25, 35, 50})).damage);
}

TEST(SkillDamage, ABareHandsSkill) {
  // success 126; 185 × 340 × 435 × 0.01 × 160 / 48.5 / 730 + 20.
  EXPECT_EQ(1256u, skill_strike(caster(), mob(), bare_hands, 150, script({40, 25, 15, 50})).damage);
}

TEST(SkillDamage, ANormalSkill) {
  // success 121; 194.5 × 170 × 60.2 × 0.01 × 210 / 84 / 200 + 20.
  EXPECT_EQ(268u, skill_strike(caster(), mob(), normal, 150, script({40, 25, 15, 50})).damage);
}

TEST(SkillDamage, PlayersHitEachOtherForAtMost45Percent) {
  auto target = mob();
  target.is_user = true;
  target.max_hp = 100;
  EXPECT_EQ(45u, skill_strike(caster(), target, bare_hands, 150, script({40, 25, 15, 50})).damage);
}

TEST(SkillDamage, DummyDamageAddsToASkill) {
  // 117 as in the weapon skill, plus 117 × 50 / 100 = 58.
  auto a = caster();
  a.dummy = 50;
  EXPECT_EQ(175u, skill_strike(a, mob(), weapon, 150, script({30, 35, 50})).damage);
}

TEST(SkillDamage, ASoftHitDoesNotStagger) {
  // A weak hit on a quick target: under 10 on the hit roll.
  auto weak = caster();
  weak.stats.attack = 1;
  auto quick = mob();
  quick.stats.avoid = 1000;
  quick.stats.defence = 1000;
  const auto s = skill_strike(weak, quick, magic, 1, script({50, 70, 1}));
  EXPECT_EQ(0u, s.action & RoseCommon::DAMAGE_ACTION_HIT);
}
