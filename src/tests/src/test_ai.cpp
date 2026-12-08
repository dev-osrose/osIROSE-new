#include "gtest/gtest.h"

#include "combat/combat.h"
#include "components/combat.h"
#include "components/destination.h"
#include "components/target.h"
#include "kit/ai_kit.h"
#include "srv_set_animation.h"
#include "srv_stop.h"

#include <chrono>

// Running a monster's script: events, the first rule that holds, the Stop
// checks, hits, and the actions of this part (variables, halt, emotion).

using namespace AiKit;
using Systems::Ai::Event;
using std::chrono::seconds;

namespace {
template <typename Packet>
std::vector<const Packet*> sent(Registry& registry) {
  std::vector<const Packet*> found;
  for (const auto& m : registry.ctx<Outbox>().messages) {
    if (const auto* p = dynamic_cast<const Packet*>(m.packet.get())) found.push_back(p);
  }
  return found;
}
}  // namespace

TEST(Ai, AwakeningRunsCreatedAndTheFirstStopComesAnIntervalLater) {
  auto registry = AiKit::registry(script(pattern("Created", "[]", set_var0)));
  const auto mob = monster(registry, 5, 1000, 1000);
  Systems::Ai::awaken(registry, mob, 1, t0, fixed(1));
  ASSERT_TRUE(registry.all_of<Component::Brain>(mob));
  EXPECT_EQ(1, var0(registry, mob));
  EXPECT_EQ(t0 + seconds(2), registry.get<Component::Brain>(mob).next_stop);
}

TEST(Ai, WithoutItsScriptAMonsterHasNoBrain) {
  auto registry = AiKit::registry(script(pattern("Created", "[]", set_var0)));
  const auto mob = monster(registry, 5, 1000, 1000);
  Systems::Ai::awaken(registry, mob, 2, t0, fixed(1));
  EXPECT_FALSE(registry.all_of<Component::Brain>(mob));
  EXPECT_FALSE(Systems::Ai::react(registry, mob, Event::Stop, entt::null, 0, t0, fixed(1)));
}

TEST(Ai, OnlyTheFirstRuleThatHoldsRuns) {
  const auto set = [](int value) {
    return R"([{"Type": "SetAIVariable", "Variable": 0, "Value": )" + std::to_string(value) +
           R"(, "Operator": "Set"}])";
  };
  auto registry = AiKit::registry(script(R"([{"On": "Stop", "Rules": [
    {"Conditions": [{"Type": "Random", "Percent": 0}], "Actions": )" + set(1) + R"(},
    {"Conditions": [{"Type": "Random", "Percent": 100}], "Actions": )" + set(2) + R"(},
    {"Conditions": [], "Actions": )" + set(3) + "}]}]"));
  const auto mob = awake(registry, 5, 1000, 1000);
  EXPECT_TRUE(Systems::Ai::react(registry, mob, Event::Stop, entt::null, 0, t0, fixed(1)));
  EXPECT_EQ(2, var0(registry, mob));
}

TEST(Ai, StopRunsWhenDueAndIdle) {
  auto registry = AiKit::registry(script(pattern("Stop", "[]", set_var0)));
  const auto mob = awake(registry, 5, 1000, 1000);
  Systems::Ai::think(registry, t0 + seconds(1), fixed(1));
  EXPECT_EQ(0, var0(registry, mob));
  Systems::Ai::think(registry, t0 + seconds(2), fixed(1));
  EXPECT_EQ(1, var0(registry, mob));
  EXPECT_EQ(t0 + seconds(4), registry.get<Component::Brain>(mob).next_stop);
}

TEST(Ai, AMonsterBusyWalkingOrFightingIsCheckedAnIntervalLater) {
  auto registry = AiKit::registry(script(pattern("Stop", "[]", set_var0)));
  const auto mob = awake(registry, 5, 1000, 1000);
  registry.emplace<Component::Destination>(mob, 2000.f, 2000.f, int16_t{0}, uint16_t{1000});
  Systems::Ai::think(registry, t0 + seconds(2), fixed(1));
  EXPECT_EQ(0, var0(registry, mob));
  EXPECT_EQ(t0 + seconds(4), registry.get<Component::Brain>(mob).next_stop);
  registry.remove<Component::Destination>(mob);
  registry.emplace<Component::Target>(mob, AiKit::player(registry, 9, 1000, 1000));
  Systems::Ai::think(registry, t0 + seconds(4), fixed(1));
  EXPECT_EQ(0, var0(registry, mob));
}

TEST(Ai, TheDeadThinkNoMore) {
  auto registry = AiKit::registry(script(pattern("Stop", "[]", set_var0)));
  const auto mob = awake(registry, 5, 1000, 1000);
  registry.get<Component::Life>(mob).hp = 0;
  Systems::Ai::think(registry, t0 + seconds(2), fixed(1));
  EXPECT_EQ(0, var0(registry, mob));
}

TEST(Ai, AHitRunsDamagedUnlessFightingAndTheRateSkipsIt) {
  auto registry = AiKit::registry(script(pattern("Damaged", "[]", set_var0)));
  const auto mob = awake(registry, 5, 1000, 1000);
  const auto attacker = AiKit::player(registry, 9, 1000, 1000);
  registry.emplace<Component::Target>(mob, attacker);
  // Fighting, damage rate 50: a pick of 51 (a roll of 52, picks 0..99) is past it.
  Systems::Ai::damaged(registry, mob, attacker, 5, t0, fixed(52));
  EXPECT_EQ(0, var0(registry, mob));
  Systems::Ai::damaged(registry, mob, attacker, 5, t0, fixed(51));
  EXPECT_EQ(1, var0(registry, mob));
}

TEST(Ai, ARunawayIsNotTurnedByHits) {
  auto registry = AiKit::registry(script(pattern("Damaged", "[]", set_var0)));
  const auto mob = awake(registry, 5, 1000, 1000);
  registry.get<Component::Brain>(mob).fleeing = true;
  registry.emplace<Component::Destination>(mob, 2000.f, 2000.f, int16_t{0}, uint16_t{1000});
  Systems::Ai::damaged(registry, mob, AiKit::player(registry, 9, 1000, 1000), 5, t0, fixed(1));
  EXPECT_EQ(0, var0(registry, mob));
}

TEST(Ai, VariablesAreSetAddedAndTakenWithinZeroToFiveHundred) {
  const auto op = [](const char* operation, int value) {
    return R"({"Type": "SetAIVariable", "Variable": 0, "Value": )" + std::to_string(value) + R"(, "Operator": ")" +
           operation + R"("})";
  };
  auto registry = AiKit::registry(script(R"([{"On": "Stop", "Rules": [{"Conditions": [], "Actions": [)" +
                                         op("Set", 10) + "," + op("Add", 600) + "]}]}," +
                                         R"({"On": "Kill", "Rules": [{"Conditions": [], "Actions": [)" +
                                         op("Minus", 700) + "]}]}]"));
  const auto mob = awake(registry, 5, 1000, 1000);
  Systems::Ai::react(registry, mob, Event::Stop, entt::null, 0, t0, fixed(1));
  EXPECT_EQ(500, var0(registry, mob));
  Systems::Ai::react(registry, mob, Event::Kill, entt::null, 0, t0, fixed(1));
  EXPECT_EQ(0, var0(registry, mob));
}

TEST(Ai, HaltStopsWhereItIsAndShowsIt) {
  auto registry = AiKit::registry(script(pattern("Damaged", "[]", R"([{"Type": "HaltActions"}])")));
  const auto mob = awake(registry, 5, 1000, 1500);
  const auto attacker = AiKit::player(registry, 9, 1000, 1000);
  registry.emplace<Component::Destination>(mob, 2000.f, 2000.f, int16_t{0}, uint16_t{1000});
  registry.emplace<Component::Target>(mob, attacker);
  Systems::Ai::react(registry, mob, Event::Damaged, attacker, 5, t0, fixed(1));
  EXPECT_FALSE(registry.all_of<Component::Destination>(mob));
  EXPECT_FALSE(registry.all_of<Component::Target>(mob));
  const auto stops = sent<RoseCommon::Packet::SrvStop>(registry);
  ASSERT_EQ(1u, stops.size());
  EXPECT_EQ(5, stops[0]->get_char_id());
  EXPECT_EQ(1500.f, stops[0]->get_y());
}

TEST(Ai, AnEmotionIsShownAround) {
  auto registry = AiKit::registry(script(pattern("Stop", "[]", R"([{"Type": "PerformEmotion", "Emotion": 6}])")));
  const auto mob = awake(registry, 5, 1000, 1000);
  Systems::Ai::react(registry, mob, Event::Stop, entt::null, 0, t0, fixed(1));
  const auto shown = sent<RoseCommon::Packet::SrvSetAnimation>(registry);
  ASSERT_EQ(1u, shown.size());
  EXPECT_EQ(6, shown[0]->get_id());
  EXPECT_EQ(5, shown[0]->get_object_id());
  EXPECT_EQ(Outbox::To::Nearby, registry.ctx<Outbox>().messages.back().to);
}

TEST(Ai, TheExportsScriptsLoad) {
  const char* dir = std::getenv("ROSE_DATA_DIR");
  if (!dir) GTEST_SKIP() << "ROSE_DATA_DIR not set";
  const auto scripts = Ai::load_scripts(dir);
  EXPECT_GT(scripts.size(), 200u);
  size_t rules = 0;
  for (const auto& [id, script] : scripts) rules += script.on(Event::Stop).size();
  EXPECT_GT(rules, 200u);
}

// Combat runs Damaged for each hit a monster lives through, Dead for the
// last one.
TEST(Ai, CombatRunsDamagedAndDead) {
  auto data = std::make_shared<GameData>();
  data->ai = Ai::scripts_from_json(nlohmann::json::parse(
      script(R"([{"On": "Damaged", "Rules": [{"Conditions": [], "Actions": [{"Type": "SetAIVariable", "Variable": 0,
                    "Value": 1, "Operator": "Add"}]}]},
                {"On": "Dead", "Rules": [{"Conditions": [], "Actions": [{"Type": "SetAIVariable", "Variable": 1,
                    "Value": 1, "Operator": "Set"}]}]}])")));
  auto es = TestKit::entity_system(data);
  auto& registry = es->registry();
  const auto mob = awake(registry, 5, 520000, 520000, 10, 30);
  const auto player = TestKit::character(*es, 9);
  const auto hit = [&](int32_t damage) {
    registry.get_or_emplace<Component::Combat>(mob).damage_.emplace_back(
        0, registry.get<Component::BasicInfo>(player).id, damage);
    Combat::update(*es, mob, 0);
  };
  hit(10);
  EXPECT_EQ(1, var0(registry, mob));
  hit(30);
  EXPECT_EQ(1, var0(registry, mob));
  EXPECT_EQ(1, registry.get<Component::Brain>(mob).vars[1]);
}
