#include "gtest/gtest.h"

#include "combat/combat.h"
#include "components/combat.h"
#include "components/destination.h"
#include "kit/skill_kit.h"
#include "skills/cast_self.h"
#include "skills/casting.h"
#include "systems/movement.h"

// The casting time: a skill lands when its casting motion is over, and the
// caster does nothing else meanwhile.

using namespace std::chrono_literals;
using RoseCommon::ePacketType;
using Casting::casting_ms;

namespace {
GameData::Motions motions() {
  GameData::Motions m;
  const auto at = [](double frames) { return GameData::Timing{frames, 30}; };
  m.avatar[5] = {at(30), at(30)};
  m.avatar[6] = {at(15), at(15)};
  m.avatar[7] = {at(60), at(60)};
  m.types = {{}, {5, 5}, {6, 6}, {0, 7}};
  return m;
}

SkillRow casting(uint16_t motion, int32_t speed, uint16_t repeat = 0, int32_t repeats = 0) {
  auto r = SkillKit::row(SkillRow::self_duration);
  r.casting_motion = motion;
  r.casting_speed = speed;
  r.casting_repeat = repeat;
  r.casting_repeats = repeats;
  return r;
}

constexpr uint16_t slow_buff = 300;

struct SlowCaster : SkillKit::Caster {
  SlowCaster(uint16_t after = 0)
      : Caster([after] {
          auto d = SkillKit::data();
          d->motions = motions();
          auto r = casting(1, 100);
          r.states[0] = SkillKit::attack_up;
          r.duration = 60;
          r.changes[0] = {Battle::At::ATTACK, 10, 0};
          r.after = after;
          d->skills[slow_buff] = r;
          return d;
        }()) {}
  const Casting::Clock::time_point start = Casting::Clock::now();
  bool cast() { return SkillCast::cast_self_skill(*es, me, slow_buff, learn(slow_buff), start); }
};
}  // namespace

TEST(Casting, TheMotionAtItsSpeed) {
  EXPECT_EQ(1000u, casting_ms(casting(1, 100), motions(), 0, false));
  EXPECT_EQ(833u, casting_ms(casting(1, 120), motions(), 0, false));
  EXPECT_EQ(1000u, casting_ms(casting(1, 0), motions(), 0, false));
}

TEST(Casting, ARepeatComesAfterItAsManyTimesAsItSays) {
  EXPECT_EQ(2500u, casting_ms(casting(1, 100, 2, 3), motions(), 0, false));
}

TEST(Casting, TheCastersWeaponsMotionOrTheFirstThereIs) {
  EXPECT_EQ(2000u, casting_ms(casting(3, 100), motions(), 1, false));
  EXPECT_EQ(2000u, casting_ms(casting(3, 100), motions(), 5, false));
}

TEST(Casting, WithoutAMotionAtOnce) {
  EXPECT_EQ(0u, casting_ms(casting(0, 100), motions(), 0, false));
  EXPECT_EQ(0u, casting_ms(casting(9, 100), motions(), 0, false));
}

TEST(Casting, TheSkillLandsWhenItsMotionIsOver) {
  SlowCaster c;
  ASSERT_TRUE(c.cast());
  EXPECT_EQ(std::vector{ePacketType::PAKWC_SKILL_CAST_SELF}, c.types());
  EXPECT_TRUE(Casting::is_casting(c.registry, c.me));
  Casting::update(*c.es, c.start + 999ms);
  EXPECT_EQ(1u, c.types().size());
  Casting::update(*c.es, c.start + 1000ms);
  EXPECT_EQ((std::vector{ePacketType::PAKWC_SKILL_CAST_SELF, ePacketType::PAKWC_SKILL_EFFECT,
                         ePacketType::PAKWC_SKILL_FINISH, ePacketType::PAKWC_SPEED_CHANGED}),
            c.types());
  EXPECT_FALSE(Casting::is_casting(c.registry, c.me));
  EXPECT_TRUE(c.states().by_kind.contains(Effects::Kind::INC_ATTACK));
}

TEST(Casting, NothingElseIsDoneMeanwhile) {
  SlowCaster c;
  ASSERT_TRUE(c.cast());
  for (const auto type : {ePacketType::PAKCS_MOUSE_CMD, ePacketType::PAKCS_ATTACK, ePacketType::PAKCS_STOP,
                          ePacketType::PAKCS_TOGGLE_MOVE, ePacketType::PAKCS_SKILL_CAST_SELF}) {
    EXPECT_FALSE(Systems::may_act(c.registry, c.me, type)) << static_cast<int>(type);
  }
  EXPECT_TRUE(Systems::may_act(c.registry, c.me, ePacketType::PAKCS_NORMAL_CHAT));
  Casting::update(*c.es, c.start + 1s);
  EXPECT_TRUE(Systems::may_act(c.registry, c.me, ePacketType::PAKCS_MOUSE_CMD));
}

TEST(Casting, AfterRestoreWalksOnAndOtherwiseItStays) {
  for (const auto after : {uint16_t{0}, Casting::after_restore}) {
    SlowCaster c(after);
    c.registry.emplace<Component::Destination>(c.me, Component::Destination{530000.f, 520000.f, 0, 100});
    ASSERT_TRUE(c.cast());
    EXPECT_FALSE(c.registry.all_of<Component::Destination>(c.me));
    Casting::update(*c.es, c.start + 1s);
    const auto* walk = c.registry.try_get<Component::Destination>(c.me);
    EXPECT_EQ(after == Casting::after_restore, walk != nullptr);
    if (walk) {
      EXPECT_EQ(530000.f, walk->x);
    }
  }
}

TEST(Casting, DeathEndsACast) {
  SlowCaster c;
  ASSERT_TRUE(c.cast());
  c.hp() = 0;
  auto& registry = c.registry;
  registry.emplace_or_replace<Component::Combat>(c.me);
  Combat::update(*c.es, c.me, 0);
  EXPECT_FALSE(Casting::is_casting(registry, c.me));
}
