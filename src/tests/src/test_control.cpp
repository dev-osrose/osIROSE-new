#include "gtest/gtest.h"

#include "combat/combat.h"
#include "components/combat.h"
#include "components/destination.h"
#include "components/target.h"
#include "kit/ai_kit.h"
#include "kit/skill_kit.h"
#include "skills/cast_target.h"
#include "skills/casting.h"
#include "skills/control.h"
#include "skills/skill_effect.h"
#include "skills/skill_hit.h"
#include "srv_clear_status.h"
#include "systems/movement.h"

// States that change what one does: debuffs on monsters, sleep and
// fainting, waking, taunt, poison, disguise.

using namespace std::chrono_literals;
using RoseCommon::ePacketType;
namespace Kind = Effects::Kind;

namespace {
constexpr uint16_t debuff = 500, monster_id = 900;
constexpr uint16_t sleep_status = 76, taunt_status = 77, disguise_status = 78;

std::shared_ptr<GameData> data() {
  auto d = SkillKit::data();
  d->statuses[sleep_status] = {Kind::SLEEP, false, {}, 1};
  d->statuses[taunt_status] = {Kind::TAUNT, false, {}, 1};
  d->statuses[disguise_status] = {Kind::DISGUISE, false, {}, 0};
  auto r = SkillKit::row(9);
  r.target_filter = 5;  // enemies
  r.range = 1000;
  r.harm = true;
  r.states[0] = SkillKit::defence_down;
  r.duration = 30;
  r.changes[0] = {Battle::At::DEFENCE, 20, 0};
  d->skills[debuff] = r;
  return d;
}

struct World : SkillKit::Caster {
  World() : Caster(data()) {}
  const Casting::Clock::time_point start = Casting::Clock::now();
  Entity mob = AiKit::monster(registry, monster_id, 520500, 520000, 10, 1000);
  void put(Entity on, uint16_t kind, uint16_t status = 1, int32_t value = 0) {
    Effects::apply(registry.get_or_emplace<Component::States>(on), kind, false, {status, 1, value, start + 1h});
  }
};
}  // namespace

TEST(Control, ADebuffLandsOnAMonsterAndCutsItsStats) {
  World w;
  w.registry.get<Component::BattleStats>(w.mob).defence = 100;
  ASSERT_TRUE(SkillCast::cast_target_skill(*w.es, w.me, monster_id, debuff, w.learn(debuff), w.start));
  Casting::update(*w.es, w.start);
  const auto& states = w.registry.get<Component::States>(w.mob);
  ASSERT_TRUE(states.by_kind.contains(Kind::DEC_DEFENCE));
  const auto cut = Effects::value(states, Kind::DEC_DEFENCE);
  EXPECT_EQ(SkillEffect::adjusted(100, 0, 20, w.intelligence()), cut);
  EXPECT_EQ(std::max(100 - cut, 10), Battle::fighter(w.registry, w.mob).stats.defence);
}

TEST(Control, AsleepOrFaintedAPlayerDoesNothing) {
  World w;
  w.registry.emplace<Component::Target>(w.me, w.mob);
  w.put(w.me, Kind::SLEEP);
  Control::state_landed(w.registry, w.me, w.mob);
  EXPECT_FALSE(w.registry.all_of<Component::Target>(w.me));
  for (const auto type : {ePacketType::PAKCS_MOUSE_CMD, ePacketType::PAKCS_ATTACK, ePacketType::PAKCS_USE_ITEM,
                          ePacketType::PAKCS_SKILL_CAST_TARGET}) {
    EXPECT_FALSE(Systems::may_act(w.registry, w.me, type)) << static_cast<int>(type);
  }
  EXPECT_TRUE(Systems::may_act(w.registry, w.me, ePacketType::PAKCS_NORMAL_CHAT));
}

TEST(Control, DamageWakesASleeperAndThoseInViewAreTold) {
  World w;
  w.put(w.mob, Kind::SLEEP, sleep_status);
  w.registry.ctx<Outbox>().messages.clear();
  w.registry.emplace_or_replace<Component::Combat>(w.mob).addDamage(w.id, 0, 5);
  Combat::update(*w.es, w.mob, 0);
  EXPECT_FALSE(Control::is_stopped(w.registry, w.mob));
  EXPECT_EQ(1u, w.sent<RoseCommon::Packet::SrvClearStatus>().size());
}

TEST(Control, ATauntedMonsterTurnsOnItsTaunter) {
  World w;
  w.put(w.mob, Kind::TAUNT, taunt_status);
  Control::state_landed(w.registry, w.mob, w.me);
  ASSERT_TRUE(w.registry.all_of<Component::Target>(w.mob));
  EXPECT_EQ(w.me, w.registry.get<Component::Target>(w.mob).target);
}

TEST(Control, PoisonTakesItsValueButNeverTheLastPoint) {
  World w;
  w.put(w.mob, Kind::POISONED, 1, 300);
  Control::poison(w.registry);
  EXPECT_EQ(700, w.registry.get<Component::Life>(w.mob).hp);
  w.registry.get<Component::Life>(w.mob).hp = 200;
  Control::poison(w.registry);
  EXPECT_EQ(1, w.registry.get<Component::Life>(w.mob).hp);
}

TEST(Control, TheDisguisedAreNoTargetForEnemiesAndCastingUnmasks) {
  World w;
  w.put(w.mob, Kind::DISGUISE, disguise_status);
  EXPECT_FALSE(SkillCast::cast_target_skill(*w.es, w.me, monster_id, debuff, w.learn(debuff), w.start));
  w.registry.get<Component::States>(w.mob).by_kind.clear();
  w.put(w.me, Kind::DISGUISE, disguise_status);
  ASSERT_TRUE(SkillCast::cast_target_skill(*w.es, w.me, monster_id, debuff, w.learn(debuff), w.start));
  // It ends at the next expiry.
  EXPECT_EQ(std::vector<uint16_t>{Kind::DISGUISE},
            Effects::expire(w.registry.get<Component::States>(w.me), w.start));
}
