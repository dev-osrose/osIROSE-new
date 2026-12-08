#include "gtest/gtest.h"

#include "components/faction.h"
#include "components/inventory.h"
#include "components/level.h"
#include "components/quests.h"
#include "components/skills.h"
#include "entity_system.h"
#include "kit/item_kit.h"
#include "kit/test_kit.h"
#include "quests/engine.h"
#include "quests/quest_log.h"
#include "quests/vars.h"

using namespace QuestData;
using QuestEngine::check;
using QuestEngine::Context;
using QuestEngine::Selection;

namespace {
constexpr uint16_t quest_id = 1001;
constexpr uint8_t quest_slot = 4;

AnyCondition parse(const char* json) { return condition_from_json(nlohmann::json::parse(json)); }

class QuestConditions : public ::testing::Test {
 protected:
  void SetUp() override {
    auto data = std::make_shared<GameData>();
    data->classes[61] = {111, 121};  // a class row: two jobs
    es = TestKit::entity_system(data);
    me = TestKit::character(*es, 4000);
  }
  Registry& registry() { return es->registry(); }
  Component::Quests& quests() { return registry().get<Component::Quests>(me); }
  bool holds(const char* json) { return check(registry(), me, ctx, sel, parse(json)); }
  void give_quest() { quests().quests[quest_slot].id = quest_id; }

  std::unique_ptr<EntitySystem> es;
  Entity me = entt::null;
  Context ctx;
  Selection sel;
};
}  // namespace

TEST(QuestVars, OperatorsCompareActualWithWanted) {
  EXPECT_TRUE(QuestVars::compare(0, 4, 4));
  EXPECT_TRUE(QuestVars::compare(1, 5, 4));
  EXPECT_FALSE(QuestVars::compare(1, 4, 4));
  EXPECT_TRUE(QuestVars::compare(2, 4, 4));
  EXPECT_TRUE(QuestVars::compare(3, 3, 4));
  EXPECT_TRUE(QuestVars::compare(4, 4, 4));
  EXPECT_TRUE(QuestVars::compare(10, 1, 2));
  EXPECT_FALSE(QuestVars::compare(99, 1, 1));
}

TEST(QuestVars, TimeLeftIsNoneOnceItRanOut) {
  EXPECT_EQ(60u, QuestVars::time_left(100, 40));
  EXPECT_EQ(0u, QuestVars::time_left(100, 140));
}

TEST_F(QuestConditions, AQuestHeldIsSelected) {
  EXPECT_FALSE(holds(R"({"Type": 0, "Quest": 1001})"));
  give_quest();
  EXPECT_TRUE(holds(R"({"Type": 0, "Quest": 1001})"));
  EXPECT_EQ(quest_slot, sel.slot);
  EXPECT_FALSE(holds(R"({"Type": 0, "Quest": 0})"));
  EXPECT_EQ(quest_slot, sel.slot);  // a failed one keeps the selection
}

TEST_F(QuestConditions, QuestVariablesNeedASelectedQuestAndEpisodesDoNot) {
  give_quest();
  quests().quests[quest_slot].vars[9] = 20;
  quests().quests[quest_slot].switches = 1u << 3;
  quests().episodes[2] = -1;
  const char* var9_is_20 = R"({"Type": 1, "Variables": [{"Variable": 9, "VariableType": 0, "Value": 20, "Op": 0}]})";
  EXPECT_FALSE(holds(var9_is_20));
  sel.slot = quest_slot;
  EXPECT_TRUE(holds(var9_is_20));
  EXPECT_TRUE(holds(R"({"Type": 1, "Variables": [{"Variable": 3, "VariableType": 256, "Value": 1, "Op": 0}]})"));
  // The value is the game's 16-bit one.
  EXPECT_TRUE(holds(R"({"Type": 2, "Variables": [{"Variable": 2, "VariableType": 768, "Value": 65535, "Op": 0}]})"));
}

TEST_F(QuestConditions, QuestTimeIsTheSelectedQuestsTimeLeft) {
  give_quest();
  quests().quests[quest_slot].expires = 100;
  ctx.world_time = 40;
  sel.slot = quest_slot;
  EXPECT_TRUE(holds(R"({"Type": 8, "Time": 60, "Op": 0})"));
  ctx.world_time = 140;
  EXPECT_TRUE(holds(R"({"Type": 8, "Time": 0, "Op": 0})"));
}

TEST_F(QuestConditions, AbilitiesAreCompared) {
  EXPECT_TRUE(holds(R"({"Type": 3, "Abilities": [{"Ability": 31, "Value": 10, "Op": 2}]})"));
  EXPECT_FALSE(holds(R"({"Type": 3, "Abilities": [{"Ability": 31, "Value": 11, "Op": 2}]})"));
  EXPECT_TRUE(holds(R"({"Type": 3, "Abilities": [{"Ability": 40, "Value": 1000, "Op": 0}]})"));
  registry().get<Component::Faction>(me).points[2] = 50;
  EXPECT_TRUE(holds(R"({"Type": 3, "Abilities": [{"Ability": 83, "Value": 50, "Op": 0}]})"));
}

TEST_F(QuestConditions, AJobConditionIsAClassRowThatHasTheJob) {
  const char* class_61 = R"({"Type": 3, "Abilities": [{"Ability": 4, "Value": 61, "Op": 0}]})";
  EXPECT_FALSE(holds(class_61));
  registry().get<Component::BasicInfo>(me).job = 121;
  EXPECT_TRUE(holds(class_61));
}

TEST_F(QuestConditions, ItemsAreCountedInTheBagWornOrInTheQuest) {
  auto potion = ItemKit::def(RoseCommon::ItemType::ITEM_CONSUMABLE, 311, 12);
  potion.is_stackable = true;
  const auto stack = ItemKit::put(registry(), me, 40, potion);
  registry().get<Component::Item>(stack).count = 5;
  EXPECT_TRUE(holds(R"({"Type": 4, "Items": [{"Item": 10012, "Where": 0, "Count": 5, "Op": 0}]})"));
  EXPECT_FALSE(holds(R"({"Type": 4, "Items": [{"Item": 10012, "Where": 0, "Count": 6, "Op": 2}]})"));

  ItemKit::put(registry(), me, 3, ItemKit::def(RoseCommon::ItemType::ITEM_ARMOR, 0, 7));
  EXPECT_TRUE(holds(R"({"Type": 4, "Items": [{"Item": 3007, "Where": 3, "Count": 0, "Op": 0}]})"));
  EXPECT_FALSE(holds(R"({"Type": 4, "Items": [{"Item": 3007, "Where": 4, "Count": 0, "Op": 0}]})"));

  give_quest();
  quests().quests[quest_slot].items[2] = {13, 12, 3};
  const char* three_quest_items = R"({"Type": 4, "Items": [{"Item": 13012, "Where": 0, "Count": 3, "Op": 0}]})";
  EXPECT_FALSE(holds(three_quest_items));  // no quest selected
  sel.slot = quest_slot;
  EXPECT_TRUE(holds(three_quest_items));
}

TEST_F(QuestConditions, APositionIsAMapAndARadiusInMeters) {
  EXPECT_TRUE(holds(R"({"Type": 6, "Zone": 1, "X": 520500, "Y": 520000, "Z": 0, "Radius": 5})"));
  EXPECT_FALSE(holds(R"({"Type": 6, "Zone": 1, "X": 520600, "Y": 520000, "Z": 0, "Radius": 5})"));
  EXPECT_FALSE(holds(R"({"Type": 6, "Zone": 2, "X": 520000, "Y": 520000, "Z": 0, "Radius": 5})"));
}

TEST_F(QuestConditions, ASkillIsHadOrNot) {
  EXPECT_TRUE(holds(R"({"Type": 9, "Skill1": 11, "Skill2": 11, "Op": 0})"));
  EXPECT_FALSE(holds(R"({"Type": 9, "Skill1": 11, "Skill2": 11, "Op": 1})"));
  registry().get<Component::Skills>(me).skills[0].set_id(11);
  EXPECT_TRUE(holds(R"({"Type": 9, "Skill1": 11, "Skill2": 11, "Op": 1})"));
}

TEST_F(QuestConditions, ARandomConditionHoldsForARollInItsRange) {
  const char* up_to_85 = R"({"Type": 10, "LowPercent": 0, "HighPercent": 85})";
  EXPECT_TRUE(holds(up_to_85));  // nothing rolled
  sel.roll = 85;
  EXPECT_TRUE(holds(up_to_85));
  sel.roll = 86;
  EXPECT_FALSE(holds(up_to_85));
}

TEST_F(QuestConditions, SwitchesAreOnOrOff) {
  EXPECT_TRUE(holds(R"({"Type": 14, "Switch": 14, "Op": 0})"));
  QuestLog::set_switch(quests(), 14, true);
  EXPECT_TRUE(holds(R"({"Type": 14, "Switch": 14, "Op": 1})"));
  EXPECT_FALSE(holds(R"({"Type": 14, "Switch": 14, "Op": 0})"));
}

TEST_F(QuestConditions, AnNpcIsSelectedWithinReach) {
  ctx.npcs = {{1001, 520000 + 5900, 520000}};
  ctx.reach = 6000;
  EXPECT_FALSE(holds(R"({"Type": 13, "Npc": 1002})"));
  EXPECT_TRUE(holds(R"({"Type": 13, "Npc": 1001})"));
  EXPECT_EQ(1001, sel.npc);
  // Within 60 m of it, not 50.
  EXPECT_TRUE(holds(R"({"Type": 21, "ObjectType": 0, "Radius": 60})"));
  EXPECT_FALSE(holds(R"({"Type": 21, "ObjectType": 0, "Radius": 50})"));
  ctx.reach = 5000;
  sel = {};
  EXPECT_FALSE(holds(R"({"Type": 13, "Npc": 1001})"));
  ctx.reach.reset();  // the server's own run: anywhere on the map
  EXPECT_TRUE(holds(R"({"Type": 13, "Npc": 1001})"));
}

TEST_F(QuestConditions, AWholeDayHoldsAndTheChannelIsInItsRange) {
  EXPECT_TRUE(holds(R"({"Type": 18, "Day": 0, "Hour1": 0, "Minute1": 0, "Hour2": 23, "Minute2": 59})"));
  EXPECT_TRUE(holds(R"({"Type": 22, "X": 1, "Y": 1})"));
  EXPECT_FALSE(holds(R"({"Type": 22, "X": 2, "Y": 3})"));
}

TEST_F(QuestConditions, WhatThisServerDoesNotHaveDoesNotHold) {
  EXPECT_FALSE(holds(R"({"Type": 5, "IsLeader": 0, "Level": 0, "Reserved": 0})"));
  EXPECT_FALSE(holds(R"({"Type": 15, "Number1": 2, "Number2": 2})"));
  EXPECT_FALSE(holds(R"({"Type": 11, "Who": 0, "Variable": 1, "Value": 0, "Op": 0})"));
  EXPECT_TRUE(sel.server_only);
  EXPECT_FALSE(holds(R"({"Type": 12, "Zone": 1, "X": 34, "Y": 32, "Event": 1})"));
  EXPECT_FALSE(holds(R"({"Type": 99})"));
}
