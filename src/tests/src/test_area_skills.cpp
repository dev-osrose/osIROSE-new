#include "gtest/gtest.h"

#include "components/destination.h"
#include "components/position.h"
#include "components/states.h"
#include "data_consts.h"
#include "kit/ai_kit.h"
#include "kit/skill_kit.h"
#include "skills/area.h"
#include "skills/cast_position.h"
#include "skills/cast_self.h"
#include "skills/casting.h"
#include "skills/control.h"
#include "srv_skill_cancel.h"
#include "srv_skill_cast_position.h"
#include "srv_skill_damage.h"
#include "srv_skill_effect.h"
#include "srv_skill_finish.h"
#include "srv_skill_start.h"
#include "systems/movement.h"

#include <cmath>
#include <limits>

// Skills that reach everyone around a point (Skill_DamageToAROUND): around
// the caster (type 17) or a spot (type 7, PAKCS_SKILL_CAST_POSITION).

using namespace RoseCommon::Packet;
using namespace std::chrono_literals;
using RoseCommon::ePacketType;

namespace {
constexpr uint16_t whirl = 600, meteor = 601, weakening = 602;
constexpr uint16_t near_id = 901, nearer_id = 902, far_id = 903;
constexpr uint16_t filter_enemy = 5;
constexpr int32_t scope = 600, range = 1000;

std::shared_ptr<GameData> data() {
  auto d = SkillKit::data();
  auto w = SkillKit::row(Area::around_self);
  w.target_filter = filter_enemy;
  w.scope = scope;
  w.power = 150;
  w.damage_type = 1;
  w.harm = true;
  w.costs[0] = {Battle::At::MP, 10};
  d->skills[whirl] = w;
  auto m = w;
  m.kind = Area::spot;
  m.range = range;
  d->skills[meteor] = m;
  auto s = w;
  s.states[0] = SkillKit::defence_down;
  s.duration = 30;
  s.changes[0] = {Battle::At::DEFENCE, 20, 0};
  d->skills[weakening] = s;
  return d;
}

struct AreaCaster : SkillKit::Caster {
  AreaCaster() : Caster(data()) {
    auto& stats = registry.get<Component::BattleStats>(me);
    stats.hit = 1000;
    stats.attack = 200;
  }
  const Casting::Clock::time_point start = Casting::Clock::now();
  Entity monster(uint16_t id, float x, float y = 520000, int32_t hp = 100000) {
    return AiKit::monster(registry, id, x, y, 10, hp);
  }
  int32_t hp_of(Entity e) { return registry.get<Component::Life>(e).hp; }
  bool cast_self(uint16_t skill) { return SkillCast::cast_self_skill(*es, me, skill, learn(skill), start); }
  bool cast_at(uint16_t skill, float x, float y) {
    return SkillCast::cast_position_skill(*es, me, skill, learn(skill), x, y, start);
  }
  void tick(std::chrono::milliseconds after = 0ms) { Casting::update(*es, start + after); }
};
}  // namespace

TEST(AreaSkills, AroundTheCasterHitsThoseInScopeOnly) {
  AreaCaster c;
  const auto a = c.monster(near_id, 520300);
  const auto b = c.monster(nearer_id, 520000, 520400);
  const auto out = c.monster(far_id, 521000);
  const auto hp = c.hp();
  ASSERT_TRUE(c.cast_self(whirl));
  c.tick();
  EXPECT_LT(c.hp_of(a), 100000);
  EXPECT_LT(c.hp_of(b), 100000);
  EXPECT_EQ(100000, c.hp_of(out));
  EXPECT_EQ(hp, c.hp());  // the caster is not hit
  const auto hits = c.sent<SrvSkillDamage>();
  ASSERT_EQ(2u, hits.size());
  for (const auto& [hit, to] : hits) {
    EXPECT_EQ(Outbox::To::Nearby, to);
    EXPECT_EQ(whirl, hit->get_id());
    EXPECT_EQ(c.id, hit->get_source());
    EXPECT_NE(0u, hit->get_action() & RoseCommon::DAMAGE_ACTION_IMMEDIATE);
  }
  // By object id.
  EXPECT_EQ(near_id, hits[0].first->get_target());
  EXPECT_EQ(nearer_id, hits[1].first->get_target());
  EXPECT_EQ(1u, c.sent<SrvSkillFinish>().size());
  EXPECT_FALSE(c.registry.all_of<Component::States>(c.me) && !c.states().by_kind.empty());
}

TEST(AreaSkills, OneCastKillsTwo) {
  AreaCaster c;
  const auto a = c.monster(near_id, 520300, 520000, 1);
  const auto b = c.monster(nearer_id, 520000, 520300, 1);
  ASSERT_TRUE(c.cast_self(whirl));
  c.tick();
  EXPECT_EQ(0, c.hp_of(a));
  EXPECT_EQ(0, c.hp_of(b));
  const auto hits = c.sent<SrvSkillDamage>();
  ASSERT_EQ(2u, hits.size());
  for (const auto& [hit, to] : hits) EXPECT_NE(0u, hit->get_action() & RoseCommon::DAMAGE_ACTION_DEAD);
}

TEST(AreaSkills, ItsStatesRideInTheDamage) {
  AreaCaster c;
  const auto a = c.monster(near_id, 520300);
  ASSERT_TRUE(c.cast_self(weakening));
  c.tick();
  const auto hits = c.sent<SrvSkillDamage>();
  ASSERT_EQ(1u, hits.size());
  EXPECT_NE(0, hits[0].first->get_state());
  EXPECT_TRUE(Control::has_state(c.registry, a, Effects::Kind::DEC_DEFENCE));
  EXPECT_TRUE(c.sent<SrvSkillEffect>().empty());
}

TEST(AreaSkills, ASpotIsShownWalkedToThenHitAround) {
  AreaCaster c;
  const float x = 522500, y = 520000;  // 2500 away; the skill reaches 1000
  const auto there = c.monster(near_id, x + 200, y);
  const auto mp = c.mp();
  ASSERT_TRUE(c.cast_at(meteor, x, y));
  const auto shown = c.sent<SrvSkillCastPosition>();
  ASSERT_EQ(1u, shown.size());
  EXPECT_EQ(Outbox::To::Nearby, shown[0].second);
  EXPECT_EQ(c.id, shown[0].first->get_source());
  EXPECT_EQ(meteor, shown[0].first->get_id());
  EXPECT_FLOAT_EQ(x, shown[0].first->get_x());
  c.tick();
  const auto* walk = c.registry.try_get<Component::Destination>(c.me);
  ASSERT_NE(nullptr, walk);
  EXPECT_FLOAT_EQ(x, walk->x);
  EXPECT_EQ(mp, c.mp());  // paid when it gets there
  EXPECT_EQ(100000, c.hp_of(there));
  auto& pos = c.registry.get<Component::Position>(c.me);
  pos.x = x - 900;
  c.tick(1s);
  EXPECT_LT(c.mp(), mp);
  EXPECT_LT(c.hp_of(there), 100000);
  EXPECT_TRUE(c.sent<SrvSkillStart>().empty());  // that is for target skills
  EXPECT_EQ(1u, c.sent<SrvSkillFinish>().size());
}

TEST(AreaSkills, ASpotRefusedUnseen) {
  AreaCaster c;
  EXPECT_FALSE(c.cast_at(meteor, std::numeric_limits<float>::quiet_NaN(), 520000));
  EXPECT_FALSE(c.cast_at(whirl, 520000, 520000));  // not a spot skill
  c.mp() = 0;
  EXPECT_FALSE(c.cast_at(meteor, 520000, 520000));
  EXPECT_TRUE(c.registry.ctx<Outbox>().messages.empty());
}

TEST(AreaSkills, ASpotItCannotPayForWhenThereIsCanceled) {
  AreaCaster c;
  ASSERT_TRUE(c.cast_at(meteor, 522500, 520000));
  c.mp() = 0;
  c.registry.get<Component::Position>(c.me).x = 522000;
  c.tick();
  const auto canceled = c.sent<SrvSkillCancel>();
  ASSERT_EQ(1u, canceled.size());
  EXPECT_EQ(SrvSkillCancel::NEED_ABILITY, canceled[0].first->get_result());
  EXPECT_FALSE(c.registry.all_of<Component::Casting>(c.me));
}

TEST(AreaSkills, AsleepNoSpot) {
  AreaCaster c;
  Effects::apply(c.registry.get_or_emplace<Component::States>(c.me), Effects::Kind::SLEEP, false,
                 {1, 1, 0, c.start + 1h});
  EXPECT_FALSE(Systems::may_act(c.registry, c.me, ePacketType::PAKCS_SKILL_CAST_POSITION));
}
