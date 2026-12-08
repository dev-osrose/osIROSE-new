#include "gtest/gtest.h"

#include "components/destination.h"
#include "components/target.h"
#include "kit/ai_kit.h"
#include "srv_move.h"

#include <cmath>

// The script's moves (the original's AI_Action.cpp, SetCMD_MOVE2D): where to,
// at which speed, shown to those near, and only where monsters may walk.

using namespace AiKit;
using Systems::Ai::Event;
using RoseCommon::Packet::SrvMove;

namespace {
// Script 1 doing `action` on Stop.
Registry with(const std::string& action, WalkData walk = {}) {
  return AiKit::registry(script(pattern("Stop", "[]", "[" + action + "]")), std::move(walk));
}

void stop(Registry& registry, Entity mob, int32_t roll = 1) {
  Systems::Ai::react(registry, mob, Event::Stop, entt::null, 0, t0, fixed(roll));
}

std::vector<const SrvMove*> moves(Registry& registry) {
  std::vector<const SrvMove*> found;
  for (const auto& m : registry.ctx<Outbox>().messages) {
    if (const auto* p = dynamic_cast<const SrvMove*>(m.packet.get())) {
      EXPECT_EQ(Outbox::To::Nearby, m.to);
      found.push_back(p);
    }
  }
  return found;
}

const Component::Destination& going(const Registry& registry, Entity mob) {
  return registry.get<Component::Destination>(mob);
}
}  // namespace

TEST(AiMoves, AWanderWalksUpToItsDistanceOnEachAxisAndIsShown) {
  auto registry = with(R"({"Type": "MoveToRandomPosition", "Distance": 4, "IsRunning": false})");
  const auto mob = awake(registry, 5, 10000, 20000);
  stop(registry, mob);  // the lowest pick: 4 m back on each axis
  ASSERT_TRUE(registry.all_of<Component::Destination>(mob));
  EXPECT_EQ(9600.f, going(registry, mob).x);
  EXPECT_EQ(19600.f, going(registry, mob).y);
  EXPECT_EQ(walk_speed, registry.get<Component::ComputedValues>(mob).runSpeed);
  EXPECT_EQ(RoseCommon::MoveMode::WALK, registry.get<Component::ComputedValues>(mob).moveMode);
  const auto shown = moves(registry);
  ASSERT_EQ(1u, shown.size());
  EXPECT_EQ(5, shown[0]->get_id());
  EXPECT_EQ(9600.f, shown[0]->get_x());
  EXPECT_EQ(19600.f, shown[0]->get_y());
  EXPECT_EQ(static_cast<uint16_t>(std::hypot(400.f, 400.f)), shown[0]->get_distance());
  EXPECT_EQ(SrvMove::WALK, shown[0]->get_move_mode());

  registry.ctx<Outbox>().messages.clear();
  stop(registry, mob, 100000);  // the highest pick: just under 4 m on
  EXPECT_EQ(10399.f, going(registry, mob).x);
}

TEST(AiMoves, AWanderIsAtMostFifteenMetres) {
  auto registry = with(R"({"Type": "MoveToRandomPosition", "Distance": 40, "IsRunning": false})");
  const auto mob = awake(registry, 5, 10000, 10000);
  stop(registry, mob);
  EXPECT_EQ(8500.f, going(registry, mob).x);
}

TEST(AiMoves, BackAroundHomeRunning) {
  auto registry = with(R"({"Type": "MoveToRandomSpawnLocation", "Distance": 6, "IsRunning": true})");
  const auto mob = awake(registry, 5, 10000, 10000);
  registry.replace<Component::Home>(mob, 50000.f, 60000.f);
  stop(registry, mob);
  EXPECT_EQ(49400.f, going(registry, mob).x);
  EXPECT_EQ(59400.f, going(registry, mob).y);
  EXPECT_EQ(run_speed, registry.get<Component::ComputedValues>(mob).runSpeed);
  EXPECT_EQ(RoseCommon::MoveMode::RUN, registry.get<Component::ComputedValues>(mob).moveMode);
  EXPECT_EQ(SrvMove::RUN, moves(registry).at(0)->get_move_mode());
}

TEST(AiMoves, NowhereItMayNotWalk) {
  WalkData shut;
  shut.maps[1];  // map 1 has data, none of it here: blocked
  auto registry = with(R"({"Type": "MoveToRandomPosition", "Distance": 4, "IsRunning": false})", std::move(shut));
  const auto mob = awake(registry, 5, 10000, 10000);
  stop(registry, mob);
  EXPECT_FALSE(registry.all_of<Component::Destination>(mob));
  EXPECT_TRUE(moves(registry).empty());
}

TEST(AiMoves, AwayFromItsTargetDroppingIt) {
  auto registry = with(R"({"Type": "MoveAwayFromTarget", "Distance": 5, "IsRunning": true})");
  const auto mob = awake(registry, 5, 10000, 10000);
  registry.emplace<Component::Target>(mob, AiKit::player(registry, 9, 12000, 10000));
  stop(registry, mob);
  EXPECT_EQ(9500.f, going(registry, mob).x);
  EXPECT_EQ(10000.f, going(registry, mob).y);
  EXPECT_FALSE(registry.all_of<Component::Target>(mob));
}

TEST(AiMoves, NearTheCharacterAScanFound) {
  auto registry = AiKit::registry(script(pattern(
      "Stop",
      R"([{"Type": "SelectNearestCharacterByType", "Distance": 20, "IsAllied": false, "MinimumLevelDifference": -99,
           "MaxmimumLevelDifference": 99, "CharacterCount": 1}])",
      R"([{"Type": "MoveToRandomPositionOfSelectedCharacter", "IsRunning": true}])")));
  const auto mob = awake(registry, 5, 10000, 10000);
  AiKit::player(registry, 9, 11000, 10500);
  stop(registry, mob);  // 2 m back on each axis from it
  EXPECT_EQ(10800.f, going(registry, mob).x);
  EXPECT_EQ(10300.f, going(registry, mob).y);
}

TEST(AiMoves, RunningAwayTillAnotherMove) {
  auto registry = AiKit::registry(script(R"([{"On": "Damaged", "Rules": [{"Conditions": [],
      "Actions": [{"Type": "RunAway", "Distance": 4}]}]},
    {"On": "Stop", "Rules": [{"Conditions": [], "Actions": [{"Type": "MoveToRandomPosition", "Distance": 4}]}]}])"));
  const auto mob = awake(registry, 5, 10000, 10000);
  registry.replace<Component::Home>(mob, 30000.f, 30000.f);
  Systems::Ai::react(registry, mob, Event::Damaged, entt::null, 5, t0, fixed(1));
  EXPECT_TRUE(registry.get<Component::Brain>(mob).fleeing);
  EXPECT_EQ(29600.f, going(registry, mob).x);
  EXPECT_EQ(run_speed, registry.get<Component::ComputedValues>(mob).runSpeed);
  stop(registry, mob);
  EXPECT_FALSE(registry.get<Component::Brain>(mob).fleeing);
}
