#include "gtest/gtest.h"

#include "game_data.h"
#include "quests/quest_db.h"

#include <cstdlib>

using namespace QuestData;

namespace {
const auto scripts = nlohmann::json::parse(R"([{"File": "a.qsd", "Patterns": [[
    {"Name": "first", "CheckNext": true,
     "Conditions": [{"Type": 0, "Quest": 7}, {"Type": 99, "Whatever": 1}],
     "Rewards": [{"Type": 1, "Item": 10001, "Op": 1, "Count": 2, "PartyOption": 1}]},
    {"Name": "second", "CheckNext": true, "Conditions": null, "Rewards": [{"Type": 10}]}
], [
    {"Name": "other", "CheckNext": false, "Conditions": [],
     "Rewards": [{"Type": 9, "NextTrigger": "first\u0000"}, {"Type": 34, "Hide": 2}]}
]]}])");
}  // namespace

TEST(QuestHash, MatchesTheClient) {
  EXPECT_EQ(2274078056u, hash("QU-point"));
  EXPECT_EQ(3640160918u, hash("PvP10-002"));
  EXPECT_EQ(1713221989u, hash("209_01_reset"));
  EXPECT_EQ(508504949u, hash("Tutorial07button"));
}

TEST(QuestHash, CaseDoesNotMatterAndTheEmptyNameIsTheFirstSeed) {
  EXPECT_EQ(hash("QU-point"), hash("qu-POINT"));
  EXPECT_NE(hash("QU-point"), hash("QU-poinu"));
  EXPECT_EQ(0xDEADC0DEu, hash(""));
}

TEST(QuestDb, TriggersAreFoundByTheHashOfTheirName) {
  const auto db = Db::from_json(scripts);
  ASSERT_EQ(3u, db.size());
  const auto first = db.find("FIRST");
  ASSERT_TRUE(first.has_value());
  const auto& trigger = db.at(*first);
  EXPECT_EQ("first", trigger.name);
  EXPECT_EQ(hash("first"), trigger.hash);
  ASSERT_EQ(2u, trigger.conditions.size());
  EXPECT_EQ(7, std::get<Condition::Quest>(trigger.conditions[0]).quest);
  EXPECT_EQ(99u, std::get<Condition::Other>(trigger.conditions[1]).kind);
  const auto& item = std::get<Reward::Item>(trigger.rewards.at(0));
  EXPECT_EQ(10001, item.item);
  EXPECT_EQ(1, item.op);
  EXPECT_EQ(2, item.count);
  EXPECT_TRUE(item.party);
  EXPECT_FALSE(db.find("nothing").has_value());
}

TEST(QuestDb, CheckNextStaysWithinItsPattern) {
  const auto db = Db::from_json(scripts);
  const auto second = db.next(*db.find("first"));
  ASSERT_TRUE(second.has_value());
  EXPECT_TRUE(std::holds_alternative<Reward::ResetStats>(db.at(*second).rewards.at(0)));
  EXPECT_TRUE(db.at(*second).conditions.empty());
  // The last of its pattern: "other" is not tried after it.
  EXPECT_FALSE(db.next(*second).has_value());
  EXPECT_FALSE(db.next(*db.find("other")).has_value());
}

TEST(QuestDb, ANamedTriggerLosesItsTrailingNuls) {
  const auto db = Db::from_json(scripts);
  const auto& other = db.at(*db.find("other"));
  EXPECT_EQ("first", std::get<Reward::NextTrigger>(other.rewards.at(0)).name);
  EXPECT_EQ(2, std::get<Reward::ShowNpc>(other.rewards.at(1)).op);
}

TEST(QuestDb, ABadConditionNamesItsTrigger) {
  const auto bad = nlohmann::json::parse(R"([{"Patterns": [[{"Name": "broken", "Conditions": [{"Type": 0}]}]]}])");
  try {
    Db::from_json(bad);
    FAIL() << "no throw";
  } catch (const std::runtime_error& e) {
    EXPECT_NE(std::string(e.what()).find("broken"), std::string::npos);
  }
}

TEST(QuestDb, QuestsTimeLimitsComeFromTheirOwnList) {
  Db db;
  db.set_limits(nlohmann::json::parse(R"([{"Id": 106, "TimeLimit": 180}, {"Id": 107, "TimeLimit": 90}])"));
  EXPECT_EQ(180u, db.time_limit(106));
  EXPECT_EQ(90u, db.time_limit(107));
  EXPECT_EQ(0u, db.time_limit(1));
}

TEST(QuestDb, TheGamesTriggersAllLoad) {
  const char* dir = std::getenv("ROSE_DATA_DIR");
  if (!dir) GTEST_SKIP() << "ROSE_DATA_DIR not set";
  const auto data = load_game_data(dir);
  EXPECT_GT(data.quests.size(), 1000u);
  ASSERT_TRUE(data.quests.find("QU-point").has_value());
  EXPECT_GT(data.quests.time_limit(106), 0u);
}

TEST(QuestDb, NestedAndRenamedFieldsAreRead) {
  const auto c17 = condition_from_json(nlohmann::json::parse(
      R"({"Type": 17, "Npc1": {"Npc": 1088, "Variable": 2}, "Npc2": {"Npc": 1087, "Variable": 3}, "Op": 2})"));
  const auto& npcs = std::get<Condition::NpcVariables>(c17);
  EXPECT_EQ(1088, npcs.first.npc);
  EXPECT_EQ(3, npcs.second.variable);
  const auto c4 =
      condition_from_json(nlohmann::json::parse(R"({"Type": 4, "Items": [{"Item": 12453, "Where": 12, "Count": 1, "Op": 2}]})"));
  EXPECT_EQ(12, std::get<Condition::Items>(c4).items.at(0).place);
  const auto c18 = condition_from_json(nlohmann::json::parse(
      R"({"Type": 18, "Day": 0, "Hour1": 17, "Minute1": 1, "Hour2": 17, "Minute2": 31})"));
  EXPECT_EQ(31, std::get<Condition::TimeOfDay>(c18).to_minute);
  const auto r5 = reward_from_json(nlohmann::json::parse(
      R"({"Type": 5, "Target": 1, "Equation": 2, "Value": 1000, "Item": 0, "PartyOption": 0, "ItemOption": 0})"));
  EXPECT_EQ(1000, std::get<Reward::Calculated>(r5).value);
  const auto r13 = reward_from_json(
      nlohmann::json::parse(R"({"Type": 13, "Who": 0, "Seconds": 180, "Trigger": "209_01_reset"})"));
  EXPECT_EQ("209_01_reset", std::get<Reward::Delayed>(r13).trigger);
  EXPECT_EQ(180u, std::get<Reward::Delayed>(r13).seconds);
}
