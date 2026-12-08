#include "gtest/gtest.h"

#include "combat/combat.h"
#include "components/combat.h"
#include "components/life.h"
#include "components/states.h"
#include "kit/ai_kit.h"
#include "kit/skill_kit.h"
#include "skills/effects.h"

// The damage shield (ING_SHIELD_DAMAGE): a shielded player hit by a
// monster gives it back the shield skill's share of the damage
// (Give_DAMAGE), within reach, unless the attacker is shielded too.

using namespace std::chrono_literals;
namespace Kind = Effects::Kind;

namespace {
constexpr uint16_t shield_skill = 800, monster_id = 900;
constexpr int32_t share = 50;  // the shield skill's power: the share given back, in percent

std::shared_ptr<GameData> data() {
  auto d = SkillKit::data();
  auto s = SkillKit::row(GameData::Skill::self_duration);
  s.power = share;
  d->skills[shield_skill] = s;
  return d;
}

struct Shielded : SkillKit::Caster {
  Shielded() : Caster(data()) {
    auto& life = registry.get<Component::Life>(me);
    life.hp = life.maxHp = 10000;  // the hits do not kill it
  }
  void shield(Entity e) {
    Effects::apply(registry.get_or_emplace<Component::States>(e), Kind::SHIELD_DAMAGE, false,
                   {1, shield_skill, 0, Effects::Clock::now() + 1h});
  }
  // `mob` hits the player for `damage`; what the monster has left after.
  int32_t hit_by(Entity mob, int32_t damage) {
    registry.get_or_emplace<Component::Combat>(me).addDamage(monster_id, 0, damage);
    Combat::update(*es, me, 0);
    if (registry.all_of<Component::Combat>(mob)) Combat::update(*es, mob, 0);
    return registry.get<Component::Life>(mob).hp;
  }
};
}  // namespace

TEST(DamageShield, AShieldedPlayerGivesBackItsShare) {
  Shielded s;
  const auto mob = AiKit::monster(s.registry, monster_id, 520300, 520000, 10, 1000);
  s.shield(s.me);
  EXPECT_EQ(1000 - 100 * share / 100, s.hit_by(mob, 100));
}

TEST(DamageShield, NotWithoutAShieldOutOfReachOrOnAShieldedAttacker) {
  {
    Shielded s;
    const auto mob = AiKit::monster(s.registry, monster_id, 520300, 520000, 10, 1000);
    EXPECT_EQ(1000, s.hit_by(mob, 100));
  }
  {
    Shielded s;
    const auto mob = AiKit::monster(s.registry, monster_id, 525000, 520000, 10, 1000);  // 5000 away
    s.shield(s.me);
    EXPECT_EQ(1000, s.hit_by(mob, 100));
  }
  {
    Shielded s;
    const auto mob = AiKit::monster(s.registry, monster_id, 520300, 520000, 10, 1000);
    s.shield(s.me);
    s.shield(mob);
    EXPECT_EQ(1000, s.hit_by(mob, 100));
  }
}

TEST(DamageShield, WhatItGivesBackCanKill) {
  Shielded s;
  const auto mob = AiKit::monster(s.registry, monster_id, 520300, 520000, 10, 30);
  s.shield(s.me);
  EXPECT_EQ(0, s.hit_by(mob, 100));
}
