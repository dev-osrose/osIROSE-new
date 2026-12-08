#include "gtest/gtest.h"

#include "cmapclient.h"
#include "components/target.h"
#include "kit/ai_kit.h"
#include "kit/test_kit.h"

// The spawn packets say what each one targets. A target can be gone by then:
// a monster killed and deleted while the player still had it targeted. Its
// components were read anyway, and the map crashed when that player came into
// someone's view (2026-12-08, #354). Gone, it is no target.

namespace {
constexpr uint16_t monster_id = 900;

struct SpawnTargets : ::testing::Test {
  std::unique_ptr<EntitySystem> es = TestKit::entity_system(std::make_shared<GameData>());
  Registry& registry = es->registry();
  Entity player = TestKit::character(*es, 1);
  Entity mob = AiKit::monster(registry, monster_id, 520000, 520000);
};
}  // namespace

TEST_F(SpawnTargets, APlayersTargetIsShown) {
  registry.emplace_or_replace<Component::Target>(player, mob);
  EXPECT_EQ(monster_id, CMapClient::create_srv_player_char(*es, player).get_targetId());
}

TEST_F(SpawnTargets, APlayersGoneTargetIsNone) {
  registry.emplace_or_replace<Component::Target>(player, mob);
  registry.destroy(mob);
  EXPECT_EQ(0, CMapClient::create_srv_player_char(*es, player).get_targetId());
}

TEST_F(SpawnTargets, NotTheOneThatTookItsPlace) {
  registry.emplace_or_replace<Component::Target>(player, mob);
  registry.destroy(mob);
  AiKit::monster(registry, monster_id + 1, 520000, 520000);  // reuses its slot
  EXPECT_EQ(0, CMapClient::create_srv_player_char(*es, player).get_targetId());
}

TEST_F(SpawnTargets, AMonstersGoneTargetIsNone) {
  const Entity other = TestKit::character(*es, 2);
  registry.emplace_or_replace<Component::Target>(mob, other);
  registry.destroy(other);
  EXPECT_EQ(0, CMapClient::create_srv_mob_char(*es, mob).get_targetId());
}
