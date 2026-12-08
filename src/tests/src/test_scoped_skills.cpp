#include "gtest/gtest.h"

#include "components/states.h"
#include "kit/ai_kit.h"
#include "kit/skill_kit.h"
#include "skills/cast_self.h"
#include "skills/cast_target.h"
#include "skills/casting.h"
#include "skills/control.h"
#include "srv_skill_effect.h"

// Skills with a scope on states and heals (Skill_ChangeIngSTATUS,
// Skill_START_10_11): everyone within it of the caster (a self skill) or
// of the target who passes the filter gets the skill, each its own
// PAKWC_SKILL_EFFECT.

using namespace RoseCommon::Packet;
using namespace std::chrono_literals;
namespace Kind = Effects::Kind;

namespace {
constexpr uint16_t rally = 700, war_cry = 701, mass_heal = 702;
constexpr uint16_t near_id = 2, far_id = 3, monster_id = 900;
constexpr uint16_t filter_ally = 3, filter_enemy = 5;
constexpr int32_t scope = 600;

std::shared_ptr<GameData> data() {
  auto d = SkillKit::data();
  auto r = SkillKit::row(GameData::Skill::self_duration);  // a buff for those around
  r.target_filter = filter_ally;
  r.scope = scope;
  r.states[0] = SkillKit::attack_up;
  r.duration = 30;
  r.changes[0] = {Battle::At::ATTACK, 20, 0};
  d->skills[rally] = r;
  auto w = r;  // a debuff on the enemies around
  w.kind = GameData::Skill::self_state;
  w.target_filter = filter_enemy;
  w.harm = true;
  w.states[0] = SkillKit::defence_down;
  w.changes[0] = {Battle::At::DEFENCE, 20, 0};
  d->skills[war_cry] = w;
  auto h = SkillKit::row(GameData::Skill::target_instant);  // a heal around the target
  h.target_filter = filter_ally;
  h.range = 1000;
  h.scope = scope;
  h.changes[0] = {Battle::At::HP, 50, 0};
  d->skills[mass_heal] = h;
  return d;
}

struct Scoped : SkillKit::Caster {
  Scoped() : Caster(data()) {}
  const Casting::Clock::time_point start = Casting::Clock::now();
  Entity near = TestKit::character(*es, near_id, 520300, 520000);
  Entity far = TestKit::character(*es, far_id, 521500, 520000);
  bool has(Entity e, uint16_t kind) { return Control::has_state(registry, e, kind); }
};
}  // namespace

TEST(ScopedSkills, ABuffWithAScopeReachesThoseAroundItsFilterPasses) {
  Scoped s;
  ASSERT_TRUE(SkillCast::cast_self_skill(*s.es, s.me, rally, s.learn(rally), s.start));
  Casting::update(*s.es, s.start);
  EXPECT_TRUE(s.has(s.me, Kind::INC_ATTACK));
  EXPECT_TRUE(s.has(s.near, Kind::INC_ATTACK));
  EXPECT_FALSE(s.has(s.far, Kind::INC_ATTACK));
  EXPECT_EQ(2u, s.sent<SrvSkillEffect>().size());  // one each
}

TEST(ScopedSkills, ASelfSkillForEnemiesLeavesTheCasterOut) {
  Scoped s;
  const auto mob = AiKit::monster(s.registry, monster_id, 520000, 520300);
  ASSERT_TRUE(SkillCast::cast_self_skill(*s.es, s.me, war_cry, s.learn(war_cry), s.start));
  Casting::update(*s.es, s.start);
  EXPECT_TRUE(s.has(mob, Kind::DEC_DEFENCE));
  EXPECT_FALSE(s.has(s.me, Kind::DEC_DEFENCE));
  EXPECT_FALSE(s.has(s.near, Kind::DEC_DEFENCE));
}

TEST(ScopedSkills, AHealWithAScopeHealsThoseAroundTheTarget) {
  Scoped s;
  const auto beside = TestKit::character(*s.es, 4, 520600, 520000);  // 300 from `near`, 600 from the caster
  for (const auto e : {s.me, s.near, s.far, beside}) {
    auto& life = s.registry.get<Component::Life>(e);
    life.maxHp = 1000;
    life.hp = 100;
  }
  ASSERT_TRUE(SkillCast::cast_target_skill(*s.es, s.me, near_id, mass_heal, s.learn(mass_heal), s.start));
  Casting::update(*s.es, s.start);
  EXPECT_GT(s.registry.get<Component::Life>(s.near).hp, 100);
  EXPECT_GT(s.registry.get<Component::Life>(beside).hp, 100);
  EXPECT_GT(s.registry.get<Component::Life>(s.me).hp, 100);  // 300 from the target
  EXPECT_EQ(100, s.registry.get<Component::Life>(s.far).hp);  // 1200 from it
}
