#include "gtest/gtest.h"

#include "components/passives.h"
#include "kit/item_kit.h"
#include "kit/skill_kit.h"
#include "skills/cast_self.h"
#include "skills/casting.h"
#include "skills/passives.h"
#include "skills/skill_effect.h"
#include "srv_skill_cast_self.h"
#include "srv_skill_effect.h"
#include "srv_skill_finish.h"

// Self skills: checked, paid, shown, landing with their effect and FINISH.

using namespace RoseCommon::Packet;
using RoseCommon::ePacketType;
namespace Kind = Effects::Kind;

namespace {
constexpr uint16_t buff = 200, heal = 201, sword_only = 202, hp_cost = 203;
constexpr uint16_t one_handed_sword = 211;

std::shared_ptr<GameData> data() {
  auto d = SkillKit::data();
  auto up = SkillKit::row(SkillRow::self_duration);
  up.states[0] = SkillKit::attack_up;
  up.duration = 60;
  up.changes[0] = {Battle::At::ATTACK, 30, 0};
  up.costs[0] = {Battle::At::MP, 20};
  d->skills[buff] = up;
  auto h = SkillKit::row(SkillRow::self_instant);
  h.changes[0] = {Battle::At::HP, 50, 0};
  h.costs[0] = {Battle::At::MP, 10};
  d->skills[heal] = h;
  auto sword = up;
  sword.weapons[0] = one_handed_sword;
  d->skills[sword_only] = sword;
  auto blood = h;
  blood.costs[0] = {Battle::At::HP, 40};
  d->skills[hp_cost] = blood;
  return d;
}

struct SelfCaster : SkillKit::Caster {
  SelfCaster() : Caster(data()) {}
  bool cast(uint16_t skill) { return SkillCast::cast_self_skill(*es, me, skill, learn(skill), Casting::Clock::now()); }
};
}  // namespace

TEST(CastSelf, ABuffIsPaidShownAndLandsWithItsEffectThenFinish) {
  SelfCaster c;
  const auto attack = Battle::player(c.registry, c.me).attack;
  const auto mp = c.mp();
  const auto slot = c.learn(buff);
  SkillCast::cast_self(*c.es, c.me, CliSkillCastSelf::create(static_cast<uint8_t>(slot)));
  EXPECT_EQ(mp - 20, c.mp());
  EXPECT_EQ((std::vector{ePacketType::PAKWC_SKILL_CAST_SELF, ePacketType::PAKWC_SKILL_EFFECT,
                         ePacketType::PAKWC_SKILL_FINISH, ePacketType::PAKWC_SPEED_CHANGED}),
            c.types());
  const auto [shown, to] = c.sent<SrvSkillCastSelf>().at(0);
  EXPECT_EQ(Outbox::To::Nearby, to);
  EXPECT_EQ(c.id, shown->get_target());
  EXPECT_EQ(buff, shown->get_id());
  const auto [effect, effect_to] = c.sent<SrvSkillEffect>().at(0);
  EXPECT_EQ(Outbox::To::Nearby, effect_to);
  EXPECT_EQ(c.id, effect->get_target());
  EXPECT_EQ(c.id, effect->get_source());
  EXPECT_EQ(buff, effect->get_id());
  EXPECT_EQ(c.intelligence(), effect->get_amount());
  EXPECT_EQ(1, effect->get_state());
  EXPECT_EQ(buff, c.sent<SrvSkillFinish>().at(0).first->get_id());
  const auto value = SkillEffect::adjusted(attack, 0, 30, c.intelligence());
  EXPECT_EQ(value, Effects::value(c.states(), Kind::INC_ATTACK));
  EXPECT_EQ(attack + value, Battle::player(c.registry, c.me).attack);
}

TEST(CastSelf, AnInstantHealHealsAndChangesNoStats) {
  SelfCaster c;
  c.hp() = 10;
  const auto mp = c.mp();
  EXPECT_TRUE(c.cast(heal));
  EXPECT_EQ(10 + SkillEffect::adjusted(0, 0, 50, c.intelligence()), c.hp());
  EXPECT_EQ(mp - 10, c.mp());
  EXPECT_EQ((std::vector{ePacketType::PAKWC_SKILL_CAST_SELF, ePacketType::PAKWC_SKILL_EFFECT,
                         ePacketType::PAKWC_SKILL_FINISH}),
            c.types());
}

TEST(CastSelf, WhatCannotBePaidIsRefusedUntold) {
  SelfCaster c;
  c.mp() = 19;
  EXPECT_FALSE(c.cast(buff));
  EXPECT_EQ(19, c.mp());
  // HP has to leave 1.
  c.hp() = 40;
  EXPECT_FALSE(c.cast(hp_cost));
  c.hp() = 41;
  EXPECT_TRUE(c.cast(hp_cost));
  EXPECT_EQ(1 + SkillEffect::adjusted(0, 0, 50, c.intelligence()), c.hp());
}

TEST(CastSelf, TheManaSavingPassiveCutsTheCost) {
  SelfCaster c;
  c.registry.emplace_or_replace<Component::Passives>(c.me).values[Passive::At::SAVE_MP] = {0, 25};
  const auto mp = c.mp();
  EXPECT_TRUE(c.cast(buff));
  EXPECT_EQ(mp - 15, c.mp());
}

TEST(CastSelf, SilenceSleepOrFaintingRefuse) {
  for (const auto kind : {Kind::DUMB, Kind::SLEEP, Kind::FAINTING}) {
    SelfCaster c;
    Effects::apply(c.registry.get_or_emplace<Component::States>(c.me), kind, false,
                   {1, 1, 0, Casting::Clock::now() + std::chrono::hours(1)});
    EXPECT_FALSE(c.cast(buff)) << kind;
    EXPECT_TRUE(c.types().empty());
  }
}

TEST(CastSelf, TheDeadAndOtherKindsRefuse) {
  SelfCaster c;
  c.hp() = 0;
  EXPECT_FALSE(c.cast(buff));
  c.hp() = 100;
  EXPECT_FALSE(SkillCast::cast_self_skill(*c.es, c.me, 999, 0, Casting::Clock::now()));
}

TEST(CastSelf, ASkillForAWeaponNeedsItInHand) {
  SelfCaster c;
  EXPECT_FALSE(c.cast(sword_only));
  ItemKit::put(c.registry, c.me, RoseCommon::EquippedPosition::WEAPON_R,
               ItemKit::def(RoseCommon::ItemType::ITEM_WEAPON_R, one_handed_sword, 1));
  EXPECT_TRUE(c.cast(sword_only));
}

TEST(CastSelf, AnEmptySlotDoesNothing) {
  SelfCaster c;
  SkillCast::cast_self(*c.es, c.me, CliSkillCastSelf::create(7));
  EXPECT_TRUE(c.types().empty());
}
