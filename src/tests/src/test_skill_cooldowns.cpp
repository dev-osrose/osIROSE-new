#include "gtest/gtest.h"

#include "kit/ai_kit.h"
#include "kit/skill_kit.h"
#include "skills/cast_position.h"
#include "skills/cast_self.h"
#include "skills/cast_target.h"
#include "skills/casting.h"
#include "skills/cooldowns.h"

// Skill cooldowns checked on the server: 500 ms between any two skills
// (SKILL_DELAY_TIME), each slot its skill's cooldown (column 20, 0.2 s
// units, less 100 ms), and a cooldown group (column 27) shared.

using namespace std::chrono_literals;

namespace {
constexpr uint16_t quick = 1000, slow = 1001, same_group = 1002, strike = 1003, meteor = 1004;
constexpr uint16_t monster_id = 900;
constexpr uint16_t group = 5;
constexpr int32_t two_seconds = 10;  // in 0.2 s

std::shared_ptr<GameData> data() {
  auto d = SkillKit::data();
  auto q = SkillKit::row(GameData::Skill::self_instant);
  q.changes[0] = {Battle::At::HP, 1, 0};
  d->skills[quick] = q;
  auto s = q;
  s.cooldown = two_seconds;
  s.cooldown_group = group;
  d->skills[slow] = s;
  d->skills[same_group] = s;
  auto t = SkillKit::row(3);  // a weapon skill
  t.target_filter = 5;
  t.range = 1000;
  t.power = 1;
  t.cooldown = two_seconds;
  d->skills[strike] = t;
  auto m = t;
  m.kind = 7;  // on a spot
  m.scope = 100;
  d->skills[meteor] = m;
  return d;
}

struct Cooled : SkillKit::Caster {
  Cooled() : Caster(data()) {}
  const Casting::Clock::time_point start = Casting::Clock::now();
  bool self(uint16_t skill, std::chrono::milliseconds at) {
    const auto ok = SkillCast::cast_self_skill(*es, me, skill, learn(skill), start + at);
    Casting::update(*es, start + at);
    return ok;
  }
};
}  // namespace

TEST(SkillCooldowns, HalfASecondBetweenAnyTwo) {
  Cooled c;
  ASSERT_TRUE(c.self(quick, 0ms));
  EXPECT_FALSE(c.self(slow, 400ms));
  EXPECT_TRUE(c.self(slow, 500ms));
}

TEST(SkillCooldowns, ASlotWaitsItsSkillsCooldown) {
  Cooled c;
  ASSERT_TRUE(c.self(slow, 0ms));
  EXPECT_FALSE(c.self(slow, 1800ms));
  EXPECT_TRUE(c.self(slow, 1900ms));  // 2 s less 100 ms
}

TEST(SkillCooldowns, AGroupIsShared) {
  Cooled c;
  ASSERT_TRUE(c.self(slow, 0ms));
  EXPECT_FALSE(c.self(same_group, 1000ms));  // another slot, the same group
  EXPECT_TRUE(c.self(quick, 1000ms));         // no group
  EXPECT_TRUE(c.self(same_group, 1900ms));
}

TEST(SkillCooldowns, TargetAndSpotSkillsToo) {
  Cooled c;
  AiKit::monster(c.registry, monster_id, 520300, 520000, 10, 100000);
  ASSERT_TRUE(SkillCast::cast_target_skill(*c.es, c.me, monster_id, strike, c.learn(strike), c.start));
  Casting::update(*c.es, c.start);
  EXPECT_FALSE(SkillCast::cast_target_skill(*c.es, c.me, monster_id, strike, c.learn(strike), c.start + 1s));
  ASSERT_TRUE(SkillCast::cast_position_skill(*c.es, c.me, meteor, c.learn(meteor), 520100, 520000, c.start + 1s));
  Casting::update(*c.es, c.start + 1s);
  EXPECT_FALSE(
      SkillCast::cast_position_skill(*c.es, c.me, meteor, c.learn(meteor), 520100, 520000, c.start + 1500ms));
  EXPECT_TRUE(SkillCast::cast_target_skill(*c.es, c.me, monster_id, strike, c.learn(strike), c.start + 2s));
}
