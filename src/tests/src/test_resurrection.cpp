#include "gtest/gtest.h"

#include "combat/death.h"
#include "components/level.h"
#include "components/states.h"
#include "kit/ai_kit.h"
#include "kit/skill_kit.h"
#include "skills/cast_target.h"
#include "skills/casting.h"
#include "skills/control.h"
#include "srv_clear_status.h"
#include "srv_set_exp.h"
#include "srv_skill_cast_target.h"
#include "srv_skill_effect.h"
#include "srv_skill_finish.h"

// Resurrection (skill type 20, CObjAVT::Resurrection): a dead player on
// one's side is raised where it lies with 30 % of its health, its states
// gone, and the skill's power % of the experience its death took.

using namespace RoseCommon::Packet;
using namespace std::chrono_literals;
namespace Kind = Effects::Kind;

namespace {
constexpr uint16_t raise_dead = 961, dead_id = 2, monster_id = 900;
constexpr int32_t power = 50;  // half the experience back
constexpr uint16_t filter_dead_user = 9;

std::shared_ptr<GameData> data() {
  auto d = SkillKit::data();
  auto r = SkillKit::row(20);
  r.target_filter = filter_dead_user;
  r.range = 1000;
  r.power = power;
  d->skills[raise_dead] = r;
  return d;
}

struct Raiser : SkillKit::Caster {
  Raiser() : Caster(data()) {
    auto& life = registry.get<Component::Life>(other);
    life.hp = life.maxHp = 1000;
    auto& level = registry.get<Component::Level>(other);
    level.level = 40;
    level.xp = 1'000'000;
  }
  const Casting::Clock::time_point start = Casting::Clock::now();
  Entity other = TestKit::character(*es, dead_id, 520300, 520000);
  // A monster kills `other`, slowed: it loses some experience.
  void kill() {
    Effects::apply(registry.get_or_emplace<Component::States>(other), Kind::DEC_MOVE_SPEED, false,
                   {SkillKit::slow, 1, 10, start + 1h});
    const auto mob = AiKit::monster(registry, monster_id, 521000, 520000);
    registry.get<Component::Life>(other).hp = 0;
    Battle::player_killed(registry, other, mob);
  }
  bool cast() { return SkillCast::cast_target_skill(*es, me, dead_id, raise_dead, learn(raise_dead), start); }
  uint64_t xp() { return registry.get<Component::Level>(other).xp; }
};
}  // namespace

TEST(Resurrection, ADeadPlayerIsRaisedWhereItLies) {
  Raiser r;
  r.kill();
  const auto after_death = r.xp();
  ASSERT_LT(after_death, 1'000'000u);
  ASSERT_TRUE(r.cast());
  EXPECT_EQ(1u, r.sent<SrvSkillCastTarget>().size());
  Casting::update(*r.es, r.start);
  EXPECT_EQ(300, r.registry.get<Component::Life>(r.other).hp);
  EXPECT_EQ(1u, r.sent<SrvSkillEffect>().size());
  EXPECT_EQ(1u, r.sent<SrvSkillFinish>().size());
  // Power 50: half of what the death took comes back, and it is told.
  EXPECT_EQ(after_death + (1'000'000 - after_death) / 2, r.xp());
  const auto told = r.sent<SrvSetExp>();
  ASSERT_EQ(1u, told.size());
  EXPECT_EQ(Outbox::To::Entity, told[0].second);
  // Its states are gone.
  EXPECT_FALSE(Control::has_state(r.registry, r.other, Kind::DEC_MOVE_SPEED));
  EXPECT_EQ(1u, r.sent<SrvClearStatus>().size());
}

TEST(Resurrection, TheExperienceComesBackOnce) {
  Raiser r;
  r.kill();
  ASSERT_TRUE(r.cast());
  Casting::update(*r.es, r.start);
  const auto raised = r.xp();
  r.registry.get<Component::Life>(r.other).hp = 0;  // dead again, not by a monster
  Battle::player_killed(r.registry, r.other, entt::null);
  r.registry.remove<Component::States>(r.other);
  ASSERT_TRUE(SkillCast::cast_target_skill(*r.es, r.me, dead_id, raise_dead, r.learn(raise_dead), r.start + 1h));
  Casting::update(*r.es, r.start + 1h);
  EXPECT_EQ(raised, r.xp());
}

TEST(Resurrection, NotOnTheLiving) {
  Raiser r;
  EXPECT_FALSE(r.cast());
  EXPECT_TRUE(r.sent<SrvSkillCastTarget>().empty());
}
