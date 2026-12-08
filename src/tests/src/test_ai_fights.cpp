#include "gtest/gtest.h"

#include "combat/combat.h"
#include "components/combat.h"
#include "components/target.h"
#include "kit/ai_kit.h"

// Monsters fighting players through Combat::update: swings with the phase 2
// formulas, the Kill pattern, targets that are gone.

using namespace AiKit;

namespace {
struct Fight {
  std::unique_ptr<EntitySystem> es;
  Entity mob;
  Entity player;
};

Fight fight(const std::string& rows = "[]") {
  auto data = std::make_shared<GameData>();
  data->ai = Ai::scripts_from_json(nlohmann::json::parse(rows));
  Fight f{TestKit::entity_system(data), entt::null, entt::null};
  auto& registry = f.es->registry();
  f.mob = monster(registry, 5, 520000, 520000);
  if (!data->ai.empty()) Systems::Ai::awaken(registry, f.mob, 1, t0, fixed(1));
  f.player = TestKit::character(*f.es, 9, 520100, 520000);
  return f;
}
}  // namespace

TEST(AiFights, AMonsterInReachSwingsAtAPlayer) {
  auto f = fight();
  auto& registry = f.es->registry();
  registry.emplace<Component::Target>(f.mob, f.player);
  Combat::update(*f.es, f.mob, 0);
  // Its swing put the player in combat (hit or miss).
  EXPECT_TRUE(registry.all_of<Component::Combat>(f.player));
}

TEST(AiFights, KillingAPlayerRunsItsKillPattern) {
  auto f = fight(script(pattern("Kill", "[]", set_var0)));
  auto& registry = f.es->registry();
  registry.get_or_emplace<Component::Combat>(f.player).damage_.emplace_back(0, 5, 500);
  Combat::update(*f.es, f.player, 0);
  EXPECT_EQ(0, registry.get<Component::Life>(f.player).hp);
  EXPECT_EQ(1, var0(registry, f.mob));
}

TEST(AiFights, ATargetThatIsGoneIsDropped) {
  auto f = fight();
  auto& registry = f.es->registry();
  registry.emplace<Component::Target>(f.mob, f.player);
  registry.destroy(f.player);
  Combat::update(*f.es, f.mob, 0);
  EXPECT_FALSE(registry.all_of<Component::Target>(f.mob));
}

// The clan field's Tirwins (at_tirwin1/2.aip, Stop): 3 or more of their kind
// within 20 m and no player within 25 m, and one ends itself
// (CommitSuicide, the original's Add_DAMAGE of its whole health): the crowd
// thins out while nobody is there to fight it. Not a fight between monsters.
TEST(AiFights, ACrowdWithNobodyNearThinsItself) {
  const auto rows = script(pattern("Stop", R"([
      {"Type": "SelectNearestCharacterByCount", "Distance": 20, "IsAllied": true, "MinimumLevelDifference": -5,
       "MaxmimumLevelDifference": 5, "CharacterCount": 3, "Operation": "MoreThanOrEqualTo"},
      {"Type": "SelectNearestCharacterByCount", "Distance": 25, "IsAllied": false, "MinimumLevelDifference": -50,
       "MaxmimumLevelDifference": 50, "CharacterCount": 0, "Operation": "LessThanOrEqualTo"}])",
                                   R"([{"Type": "CommitSuicide"}])"));
  auto data = std::make_shared<GameData>();
  data->ai = Ai::scripts_from_json(nlohmann::json::parse(rows));
  auto es = TestKit::entity_system(data);
  auto& registry = es->registry();
  const auto stop = [&](Entity mob) {
    Systems::Ai::react(registry, mob, Systems::Ai::Event::Stop, entt::null, 0, t0, fixed(1));
    Combat::update(*es, mob, 0);
    return registry.get<Component::Life>(mob).hp;
  };
  const auto mob = awake(registry, 5, 520000, 520000, 138, 9246);
  awake(registry, 6, 520500, 520000, 138);
  awake(registry, 7, 521000, 520000, 138);
  EXPECT_EQ(9246, stop(mob));  // two of its kind are not a crowd
  awake(registry, 8, 520000, 520500, 138);
  const auto player = TestKit::character(*es, 9, 522400, 520000);
  registry.get<Component::Level>(player).level = 120;
  EXPECT_EQ(9246, stop(mob));  // a player 24 m away
  registry.get<Component::Position>(player).x = 522600;
  EXPECT_EQ(0, stop(mob));
}
