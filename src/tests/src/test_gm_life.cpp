#include "gtest/gtest.h"

#include "combat/combat.h"
#include "components/combat.h"
#include "components/invincible.h"
#include "components/level.h"
#include "components/life.h"
#include "components/magic.h"
#include "kit/gm_kit.h"
#include "srv_damage.h"
#include "srv_set_hp_and_mp.h"

// /die, /heal and /invincible.

using GmKit::say;

TEST(GmLife, DieKillsTheGmByNoOneAndCostsNothing) {
  auto es = TestKit::entity_system();
  const auto me = GmKit::character(*es, 1, GmKit::gm);
  es->registry().get<Component::Level>(me).xp = 1000;
  EXPECT_EQ("You died", say(*es, me, "/die"));
  EXPECT_EQ(0, es->registry().get<Component::Life>(me).hp);
  EXPECT_EQ(1000u, es->registry().get<Component::Level>(me).xp);
  const auto death = GmKit::sent<RoseCommon::Packet::SrvDamage>(*es);
  ASSERT_EQ(1u, death.size());
  EXPECT_EQ(Outbox::To::Nearby, death[0].first.to);
  EXPECT_EQ(0, death[0].second->get_attackerId());
  EXPECT_EQ(1, death[0].second->get_defenderId());
  EXPECT_TRUE(death[0].second->get_action() & RoseCommon::DAMAGE_ACTION_DEAD);
  EXPECT_EQ("You are dead already", say(*es, me, "/die"));
}

TEST(GmLife, HealFillsHealthAndManaAndTellsTheClient) {
  auto es = TestKit::entity_system();
  auto& registry = es->registry();
  const auto me = GmKit::character(*es, 1, GmKit::gm);
  const auto other = GmKit::character(*es, 2, GmKit::player);
  registry.get<Component::Life>(other).hp = 5;
  registry.get<Component::Magic>(other).mp = 1;
  EXPECT_EQ("Healed Player2: HP 100, MP 50", say(*es, me, "/heal Player2"));
  EXPECT_EQ(100, registry.get<Component::Life>(other).hp);
  EXPECT_EQ(50, registry.get<Component::Magic>(other).mp);
  const auto told = GmKit::sent<RoseCommon::Packet::SrvSetHpAndMp>(*es);
  ASSERT_EQ(1u, told.size());
  EXPECT_EQ(other, told[0].first.entity);
  EXPECT_EQ(Outbox::To::Entity, told[0].first.to);
}

TEST(GmLife, HealRaisesNobodyAndReachesNoneAbove) {
  auto es = TestKit::entity_system();
  auto& registry = es->registry();
  const auto me = GmKit::character(*es, 1, GmKit::gm);
  registry.get<Component::Life>(GmKit::character(*es, 2, GmKit::player)).hp = 0;
  GmKit::character(*es, 3, GmKit::admin);
  EXPECT_EQ("Player2 is dead: a heal raises nobody", say(*es, me, "/heal Player2"));
  EXPECT_EQ("Player3 is above your level", say(*es, me, "/heal Player3"));
  EXPECT_EQ("Character Nobody is not on this map", say(*es, me, "/heal Nobody"));
  registry.get<Component::Life>(me).hp = 1;
  EXPECT_EQ("Healed Player1: HP 100, MP 50", say(*es, me, "/heal"));
}

TEST(GmLife, NothingHurtsTheInvincible) {
  auto es = TestKit::entity_system();
  auto& registry = es->registry();
  const auto me = GmKit::character(*es, 1, GmKit::gm);
  EXPECT_EQ("Invincible: on, until you say off or leave this map", say(*es, me, "/invincible"));
  EXPECT_TRUE(registry.all_of<Component::Invincible>(me));
  registry.get_or_emplace<Component::Combat>(me).damage_.emplace_back(0, 2, 50);
  Combat::update(*es, me, 0);
  EXPECT_EQ(100, registry.get<Component::Life>(me).hp);
  EXPECT_EQ("Invincible: off", say(*es, me, "/invincible off"));
  EXPECT_FALSE(registry.all_of<Component::Invincible>(me));
  EXPECT_EQ(GmKit::wrong("'maybe' is not on or off", "/invincible"), say(*es, me, "/invincible maybe"));
}
