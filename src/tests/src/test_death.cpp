#include "gtest/gtest.h"

#include "combat/combat.h"
#include "combat/death.h"
#include "combat/experience.h"
#include "components/basic_info.h"
#include "components/combat.h"
#include "components/level.h"
#include "components/life.h"
#include "components/mob.h"
#include "components/position.h"
#include "kit/test_kit.h"

// A player killed by a monster loses experience (Set_PenalEXP, which the
// client takes off by itself): from level 10, 3 % of what the level needs.

namespace {
Battle::Progress at(uint16_t level, uint64_t xp, uint64_t penalty = 0) {
  Battle::Progress p;
  p.level = level;
  p.xp = xp;
  p.penalty_xp = penalty;
  return p;
}

Entity monster(EntitySystem& es, uint16_t id) {
  auto& registry = es.registry();
  const auto entity = registry.create();
  Component::BasicInfo info{};
  info.id = id;
  registry.emplace<Component::BasicInfo>(entity, info);
  registry.emplace<Component::Mob>(entity);
  return entity;
}

// `victim` takes `damage` from `attacker` and the damage is applied.
void hit(EntitySystem& es, Entity attacker, Entity victim, int32_t damage) {
  auto& registry = es.registry();
  auto& combat = registry.get_or_emplace<Component::Combat>(victim);
  combat.damage_.emplace_back(0, registry.get<Component::BasicInfo>(attacker).id, damage);
  Combat::update(es, victim, 0);
}
}  // namespace

TEST(Death, CostsThreePercentOfALevelFromLevelTen) {
  // Level 9 loses nothing.
  auto young = at(9, 100);
  EXPECT_EQ(0u, Battle::death_penalty(young, Battle::death_penalty_percent));
  EXPECT_EQ(100u, young.xp);
  EXPECT_EQ(0u, young.penalty_xp);
  // Level 10 needs (13)(15)(20) * 0.7 = 2730; 3 % is 81.9 -> 81.
  auto p = at(10, 1000);
  EXPECT_EQ(81u, Battle::death_penalty(p, Battle::death_penalty_percent));
  EXPECT_EQ(919u, p.xp);
  EXPECT_EQ(0u, p.penalty_xp);
}

TEST(Death, WhatACharacterLacksIsOwedUpToHalfALevel) {
  auto poor = at(10, 30);
  Battle::death_penalty(poor, Battle::death_penalty_percent);
  EXPECT_EQ(0u, poor.xp);
  EXPECT_EQ(51u, poor.penalty_xp);
  // 1360 owed already: only 5 more fit under 2730 / 2.
  auto deep = at(10, 0, 1360);
  EXPECT_EQ(5u, Battle::death_penalty(deep, Battle::death_penalty_percent));
  EXPECT_EQ(1365u, deep.penalty_xp);
}

TEST(Death, AMonstersKillCostsThePlayerExperience) {
  auto es = TestKit::entity_system();
  auto& registry = es->registry();
  const auto me = TestKit::character(*es, 1);
  registry.get<Component::Level>(me).xp = 1000;
  hit(*es, monster(*es, 500), me, 1000);
  EXPECT_EQ(0, registry.get<Component::Life>(me).hp);
  EXPECT_EQ(919u, registry.get<Component::Level>(me).xp);
}

TEST(Death, APlayersKillCostsNothing) {
  auto es = TestKit::entity_system();
  auto& registry = es->registry();
  const auto me = TestKit::character(*es, 1);
  registry.get<Component::Level>(me).xp = 1000;
  hit(*es, TestKit::character(*es, 2), me, 1000);
  EXPECT_EQ(0, registry.get<Component::Life>(me).hp);
  EXPECT_EQ(1000u, registry.get<Component::Level>(me).xp);
}
