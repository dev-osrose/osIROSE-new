#include "gtest/gtest.h"

#include "components/npc.h"
#include "kit/ai_kit.h"
#include "teams.h"

// Teams and Is_ALLIED.

using namespace AiKit;

TEST(Teams, TheNumbersGiveTheAlliancesTheGameExpects) {
  static_assert(Teams::allied(Teams::player, Teams::player));
  static_assert(Teams::allied(Teams::player, Teams::npc) && Teams::allied(Teams::npc, Teams::player));
  static_assert(!Teams::allied(Teams::player, Teams::monster) && !Teams::allied(Teams::monster, Teams::player));
  static_assert(Teams::allied(Teams::monster, Teams::monster) && Teams::allied(Teams::monster, Teams::npc));
  static_assert(Teams::allied(2, 11) && !Teams::allied(11, 13));
  static_assert(!Teams::allied(Teams::enemy, Teams::enemy) && Teams::allied(Teams::enemy, Teams::player));
}

TEST(Teams, PlayersAndMonstersByTheirTeams) {
  auto registry = AiKit::registry("[]");
  const auto mob = monster(registry, 5, 0, 0);
  const auto other = monster(registry, 6, 0, 0);
  const auto player = AiKit::player(registry, 9, 0, 0);
  const auto friend_ = AiKit::player(registry, 10, 0, 0);
  EXPECT_EQ(Teams::monster, Teams::team(registry, mob));
  EXPECT_EQ(Teams::player, Teams::team(registry, player));
  EXPECT_TRUE(Teams::allied(registry, mob, other));
  EXPECT_FALSE(Teams::allied(registry, mob, player));
  EXPECT_FALSE(Teams::allied(registry, player, mob));
  // A monster on team 11 (a quest's): players' ally, not team 13's.
  registry.get<Component::BasicInfo>(mob).teamId = 11;
  registry.get<Component::BasicInfo>(other).teamId = 13;
  EXPECT_TRUE(Teams::allied(registry, mob, player));
  EXPECT_FALSE(Teams::allied(registry, mob, other));
  // Players are allies of players whatever their teams.
  registry.get<Component::BasicInfo>(friend_).teamId = 113;
  EXPECT_TRUE(Teams::allied(registry, player, friend_));
}

TEST(Teams, NPCsHaveNone) {
  auto registry = AiKit::registry("[]");
  const auto npc = monster(registry, 5, 0, 0);
  registry.emplace<Component::Npc>(npc);
  registry.get<Component::BasicInfo>(npc).teamId = Teams::npc;
  const auto player = AiKit::player(registry, 9, 0, 0);
  EXPECT_FALSE(Teams::team(registry, npc).has_value());
  EXPECT_FALSE(Teams::allied(registry, player, npc));
}
