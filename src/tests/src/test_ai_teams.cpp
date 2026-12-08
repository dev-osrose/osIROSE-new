#include "gtest/gtest.h"

#include "combat/combat.h"
#include "components/combat.h"
#include "components/destination.h"
#include "components/target.h"
#include "kit/ai_kit.h"

// The AI and fights by teams: a monster on a quest's team (11) leaves players
// (2) alone and goes for team 13.

using namespace AiKit;
using Systems::Ai::Event;

namespace {
Entity target(const Registry& registry, Entity mob) {
  const auto* t = registry.try_get<Component::Target>(mob);
  return t ? t->target : entt::null;
}

void set_team(Registry& registry, Entity entity, int32_t team) {
  registry.get<Component::BasicInfo>(entity).teamId = team;
}
}  // namespace

TEST(AiTeams, ScansTakeAlliesAndEnemiesByTeam) {
  auto registry = AiKit::registry(script(pattern("Stop",
      R"([{"Type": "SelectNearestCharacterByType", "Distance": 20, "IsAllied": false,
           "MinimumLevelDifference": -99, "MaxmimumLevelDifference": 99, "CharacterCount": 1}])",
      R"([{"Type": "AttackSelectedCharacter"}])")));
  const auto mob = awake(registry, 5, 10000, 10000);
  set_team(registry, mob, 11);
  AiKit::player(registry, 9, 10100, 10000);
  const auto rival = awake(registry, 6, 10500, 10000);
  set_team(registry, rival, 13);
  Systems::Ai::react(registry, mob, Event::Stop, entt::null, 0, t0, fixed(1));
  EXPECT_EQ(rival, target(registry, mob));
}

TEST(AiTeams, NoAbilityPickAmongAllies) {
  auto registry = AiKit::registry(script(pattern("Stop", "[]",
      R"([{"Type": "MoveToNearbyCharacterByAbility", "Distance": 20, "Ability": "Level", "More": false}])")));
  const auto mob = awake(registry, 5, 10000, 10000);
  set_team(registry, mob, 11);
  AiKit::player(registry, 9, 10100, 10000);
  Systems::Ai::react(registry, mob, Event::Stop, entt::null, 0, t0, fixed(1));
  EXPECT_TRUE(target(registry, mob) == entt::null);
}

TEST(AiTeams, AnAllyIsNoLongerChased) {
  auto registry = AiKit::registry("[]");
  const auto mob = monster(registry, 5, 10000, 10000);
  const auto player = AiKit::player(registry, 9, 13000, 10000);
  registry.emplace<Component::Target>(mob, player);
  set_team(registry, mob, Teams::player);
  Systems::Ai::chase(registry, t0, fixed(1));
  EXPECT_FALSE(registry.all_of<Component::Target>(mob));
  EXPECT_FALSE(registry.all_of<Component::Destination>(mob));
}

TEST(AiTeams, AlliesDoNotHitEachOther) {
  auto es = TestKit::entity_system();
  auto& registry = es->registry();
  const auto mob = monster(registry, 5, 520000, 520000);
  const auto player = TestKit::character(*es, 9, 520100, 520000);
  set_team(registry, mob, Teams::player);
  registry.emplace<Component::Target>(mob, player);
  registry.emplace<Component::Target>(player, mob);
  Combat::update(*es, mob, 0);
  Combat::update(*es, player, 0);
  EXPECT_FALSE(registry.all_of<Component::Combat>(player));
  EXPECT_FALSE(registry.all_of<Component::Combat>(mob));
  // Enemies again: both swing.
  set_team(registry, mob, Teams::monster);
  Combat::update(*es, mob, 0);
  Combat::update(*es, player, 0);
  EXPECT_TRUE(registry.all_of<Component::Combat>(player));
  EXPECT_TRUE(registry.all_of<Component::Combat>(mob));
}
