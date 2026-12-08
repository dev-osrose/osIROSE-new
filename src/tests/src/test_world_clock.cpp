#include "gtest/gtest.h"

#include "components/position.h"
#include "components/quests.h"
#include "entity_system.h"
#include "kit/ai_kit.h"
#include "kit/test_kit.h"
#include "quests/engine.h"
#include "quests/quest_log.h"
#include "quests/requests.h"
#include "world_clock.h"

// The world clock: ticks of 10 s since 2026-11-16 00:00 UTC from the wall
// clock, so every map server agrees and a restart keeps the time; a map's
// time of day and whether it is day there, as the client works them out.

using namespace std::chrono;

namespace {
constexpr uint16_t day_map = 20;

// Map 20 with the real day: 160 ticks, morning at 0, day 10, evening 111,
// night 124.
void with_day(GameData& data) { data.days[day_map] = {160, 0, 10, 111, 124}; }

GameData day_data() {
  GameData data;
  with_day(data);
  return data;
}

system_clock::time_point at_ms(int64_t unix_ms) { return system_clock::time_point{milliseconds{unix_ms}}; }
}  // namespace

TEST(WorldClock, CountsTenSecondsFromTheEpoch) {
  EXPECT_EQ(1000u, WorldClock::tick(at_ms(WorldClock::epoch_ms + 1000 * WorldClock::tick_ms + 5000)));
  EXPECT_EQ(0u, WorldClock::tick(at_ms(WorldClock::epoch_ms - 1)));
}

TEST(WorldClock, AMapsTimeAndWhetherItIsDay) {
  const auto data = day_data();
  // A month and 20 ticks in: zone time 20 (day).
  EXPECT_EQ(20u, WorldClock::zone_time(data, day_map, WorldClock::month + 20));
  EXPECT_TRUE(WorldClock::is_day(data, day_map, WorldClock::month + 20));
  // Day from 5 (10 / 2) to 117 ((111 + 124) / 2) inclusive.
  EXPECT_TRUE(WorldClock::is_day(data, day_map, 117));
  EXPECT_FALSE(WorldClock::is_day(data, day_map, 118));
  EXPECT_FALSE(WorldClock::is_day(data, day_map, 4));
  EXPECT_TRUE(WorldClock::is_day(data, day_map, 5));
  // The day goes round: 160 + 50.
  EXPECT_EQ(50u, WorldClock::zone_time(data, day_map, 210));
  // A map with no day cycle: always day, no zone time.
  EXPECT_EQ(std::nullopt, WorldClock::zone_time(data, 1, 210));
  EXPECT_TRUE(WorldClock::is_day(data, 1, 0));
}

TEST(WorldClock, TheMapServerTellsTheWorldTimeOfTheClock) {
  auto es = TestKit::entity_system();
  const auto now = es->get_world_time();
  EXPECT_NEAR(static_cast<double>(WorldClock::tick(system_clock::now())), static_cast<double>(now), 1.0);
  es->registry().set<WorldClock::Fixed>(12345u);
  EXPECT_EQ(12345u, es->get_world_time());
}

TEST(WorldClock, ATriggerSeesTheWorldTimeAndItsMapsTime) {
  auto data = std::const_pointer_cast<GameData>(TestKit::game_data());
  with_day(*data);
  auto es = TestKit::entity_system(data);
  const auto me = TestKit::character(*es, 4000);
  es->registry().get<Component::Position>(me).map = day_map;
  es->registry().set<WorldClock::Fixed>(WorldClock::month * 2 + 130);
  const auto ctx = QuestRequests::context(*es, me, std::nullopt);
  EXPECT_EQ(WorldClock::month * 2 + 130, ctx.world_time);
  EXPECT_EQ(130u, ctx.zone_time);
}

TEST(WorldClock, ZoneTimeConditionIsTheMapsTimeInARange) {
  auto es = TestKit::entity_system();
  const auto me = TestKit::character(*es, 4000);
  const auto night = QuestData::condition_from_json(
      nlohmann::json::parse(R"({"Type": 16, "Who": 0, "Time": 118, "EndTime": 159})"));
  QuestEngine::Context ctx;
  QuestEngine::Selection sel;
  for (const auto& [time, holds] : std::initializer_list<std::pair<std::optional<uint32_t>, bool>>{
           {118, true}, {159, true}, {100, false}, {std::nullopt, false}}) {
    ctx.zone_time = time;
    EXPECT_EQ(holds, QuestEngine::check(es->registry(), me, ctx, sel, night)) << time.value_or(0);
  }
}

TEST(WorldClock, ASavedExpiryPastTheLimitFromNowIsBroughtBack) {
  QuestData::Db db;
  db.set_limits(nlohmann::json::parse(R"([{"Id": 106, "TimeLimit": 180}])"));
  Component::Quests quests{};
  quests.quests[0] = {.id = 106, .expires = 99999};
  quests.quests[1] = {.id = 106, .expires = 1100};
  quests.quests[2] = {.id = 5, .expires = 0};
  QuestLog::clamp_expiries(quests, db, 1000);
  EXPECT_EQ(1180u, quests.quests[0].expires);
  EXPECT_EQ(1100u, quests.quests[1].expires);
  EXPECT_EQ(0u, quests.quests[2].expires);
}

namespace {
bool ai_holds(const std::string& condition, uint32_t tick) {
  using namespace AiKit;
  auto registry = AiKit::registry(script(R"([{"On": "Damaged", "Rules": [{"Conditions": [)" + condition +
                                         R"(], "Actions": )" + set_var0 + "}]}]"));
  with_day(const_cast<GameData&>(*registry.ctx<std::shared_ptr<const GameData>>()));
  registry.set<WorldClock::Fixed>(tick);
  const auto mob = awake(registry, 5, 1000, 1000);
  registry.get<Component::Position>(mob).map = day_map;
  Systems::Ai::react(registry, mob, Systems::Ai::Event::Damaged, entt::null, 0, t0, fixed(1));
  return var0(registry, mob) == 1;
}
}  // namespace

TEST(WorldClock, AMonsterKnowsDayFromNight) {
  const std::string night = R"({"Type": "TimeOfDay", "IsNight": true})";
  const std::string day = R"({"Type": "TimeOfDay", "IsNight": false})";
  EXPECT_TRUE(ai_holds(day, 50));
  EXPECT_FALSE(ai_holds(night, 50));
  EXPECT_TRUE(ai_holds(night, 130));
  EXPECT_FALSE(ai_holds(day, 130));
}

TEST(WorldClock, AMonsterChecksItsMapsTime) {
  const std::string evening = R"({"Type": "CheckZoneTime", "MinimumTime": 111, "MaximumTime": 123})";
  EXPECT_TRUE(ai_holds(evening, 111));
  EXPECT_TRUE(ai_holds(evening, WorldClock::month + 123));
  EXPECT_FALSE(ai_holds(evening, 124));
}
