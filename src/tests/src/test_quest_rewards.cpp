#include "gtest/gtest.h"

#include "components/faction.h"
#include "components/inventory.h"
#include "components/item.h"
#include "components/level.h"
#include "components/life.h"
#include "components/magic.h"
#include "components/quests.h"
#include "components/stats.h"
#include "entity_system.h"
#include "kit/item_kit.h"
#include "kit/test_kit.h"
#include "outbox.h"
#include "quests/engine.h"
#include "quests/quest_log.h"
#include "srv_quest_reward_add_value.h"
#include "srv_quest_reward_item.h"
#include "srv_quest_reward_money.h"
#include "srv_quest_reward_set_value.h"

using namespace QuestData;
using QuestEngine::Context;
using QuestEngine::Outcome;

namespace {
constexpr uint16_t quest_id = 1001;
constexpr uint16_t limited_quest = 106;
constexpr uint16_t potion_id = 12;

// One trigger per line: its name, then its conditions and rewards.
std::string trigger(const std::string& name, const std::string& conditions, const std::string& rewards,
                    bool check_next = false) {
  return R"({"Name": ")" + name + R"(", "CheckNext": )" + (check_next ? "true" : "false") +
         R"(, "Conditions": [)" + conditions + R"(], "Rewards": [)" + rewards + "]}";
}

class QuestRewards : public ::testing::Test {
 protected:
  void load(const std::vector<std::vector<std::string>>& patterns) {
    std::string json = R"([{"Patterns": [)";
    for (size_t p = 0; p < patterns.size(); ++p) {
      json += p ? ",[" : "[";
      for (size_t t = 0; t < patterns[p].size(); ++t) json += (t ? "," : "") + patterns[p][t];
      json += "]";
    }
    json += "]}]";
    auto potion = ItemKit::def(RoseCommon::ItemType::ITEM_CONSUMABLE, 311, potion_id);
    potion.is_stackable = true;
    auto data = std::const_pointer_cast<GameData>(TestKit::game_data({potion}));
    data->quests = Db::from_json(nlohmann::json::parse(json));
    data->quests.set_limits(nlohmann::json::parse(R"([{"Id": 106, "TimeLimit": 180}])"));
    es = TestKit::entity_system(data);
    me = TestKit::character(*es, 4000);
  }
  Registry& registry() { return es->registry(); }
  Component::Quests& quests() { return registry().get<Component::Quests>(me); }
  QuestEngine::Ran run(const std::string& name) { return QuestEngine::run(*es, me, hash(name), ctx); }

  template <class Packet>
  std::vector<const Packet*> sent() {
    std::vector<const Packet*> found;
    for (const auto& m : registry().ctx<Outbox>().messages) {
      if (const auto* p = dynamic_cast<const Packet*>(m.packet.get()); p && m.entity == me) found.push_back(p);
    }
    return found;
  }

  std::unique_ptr<EntitySystem> es;
  Entity me = entt::null;
  Context ctx;
};

const std::string add_quest = R"({"Type": 0, "Quest": 1001, "Op": 1})";
const std::string has_quest = R"({"Type": 0, "Quest": 1001})";
}  // namespace

TEST_F(QuestRewards, ATriggerWhoseConditionsHoldGivesItsRewards) {
  load({{trigger("start", R"({"Type": 3, "Abilities": [{"Ability": 31, "Value": 10, "Op": 2}]})", add_quest)}});
  const auto ran = run("start");
  EXPECT_EQ(Outcome::Success, ran.outcome);
  EXPECT_EQ(hash("start"), ran.hash);
  EXPECT_EQ(0, QuestLog::slot_of(quests(), quest_id));
}

TEST_F(QuestRewards, AFailedTriggerGivesNothingAndAnUnknownOneIsInvalid) {
  load({{trigger("start", R"({"Type": 3, "Abilities": [{"Ability": 31, "Value": 11, "Op": 2}]})", add_quest)}});
  EXPECT_EQ(Outcome::Invalid, run("start").outcome);
  EXPECT_FALSE(QuestLog::slot_of(quests(), quest_id).has_value());
  EXPECT_EQ(Outcome::Invalid, run("nothing").outcome);
}

TEST_F(QuestRewards, CheckNextRunsTheNextOfThePatternAndTheReplyNamesIt) {
  load({{trigger("first", has_quest, "", true), trigger("second", "", add_quest)}});
  const auto ran = run("first");
  EXPECT_EQ(Outcome::Success, ran.outcome);
  EXPECT_EQ(hash("second"), ran.hash);
}

TEST_F(QuestRewards, ANextTriggerRunsOnAndTheReplyNamesTheFirst) {
  load({{trigger("first", "", R"({"Type": 9, "NextTrigger": "second"})")},
        {trigger("second", "", add_quest)}});
  const auto ran = run("first");
  EXPECT_EQ(Outcome::Success, ran.outcome);
  EXPECT_EQ(hash("first"), ran.hash);
  EXPECT_TRUE(QuestLog::slot_of(quests(), quest_id).has_value());
}

TEST_F(QuestRewards, ATriggerLackingAnNpcOnlyTheServerCanSeeFails) {
  load({{trigger("talk", R"({"Type": 12, "Zone": 1, "X": 34, "Y": 32, "Event": 1})", add_quest)}});
  EXPECT_EQ(Outcome::Failed, run("talk").outcome);
}

TEST_F(QuestRewards, AQuestIsAddedWithItsTimeLimitDroppedChangedAndSelected) {
  ctx.world_time = 50;
  load({{trigger("add", "", R"({"Type": 0, "Quest": 106, "Op": 1})")},
        {trigger("change", R"({"Type": 0, "Quest": 106})", R"({"Type": 0, "Quest": 1001, "Op": 2})")},
        {trigger("drop", has_quest, R"({"Type": 0, "Quest": 0, "Op": 0})")}});
  ASSERT_EQ(Outcome::Success, run("add").outcome);
  const auto slot = QuestLog::slot_of(quests(), limited_quest);
  ASSERT_TRUE(slot.has_value());
  EXPECT_EQ(230u, quests().quests[*slot].expires);
  quests().quests[*slot].vars[1] = 7;
  ASSERT_EQ(Outcome::Success, run("change").outcome);
  EXPECT_EQ(slot, QuestLog::slot_of(quests(), quest_id));
  EXPECT_EQ(7, quests().quests[*slot].vars[1]);  // kept
  ASSERT_EQ(Outcome::Success, run("drop").outcome);
  EXPECT_FALSE(QuestLog::slot_of(quests(), quest_id).has_value());
}

TEST_F(QuestRewards, QuestItemsGoInTheSelectedQuest) {
  load({{trigger("give", has_quest, R"({"Type": 1, "Item": 13012, "Op": 1, "Count": 3, "PartyOption": 0})")},
        {trigger("take", has_quest, R"({"Type": 1, "Item": 13012, "Op": 0, "Count": 2, "PartyOption": 0})")}});
  quests().quests[2].id = quest_id;
  ASSERT_EQ(Outcome::Success, run("give").outcome);
  EXPECT_EQ(3u, quests().quests[2].items[0].count);
  EXPECT_EQ(13, quests().quests[2].items[0].type);
  ASSERT_EQ(Outcome::Success, run("take").outcome);
  EXPECT_EQ(1u, quests().quests[2].items[0].count);
}

TEST_F(QuestRewards, AnItemGoesInTheBagAndTheClientIsTold) {
  load({{trigger("give", "", R"({"Type": 1, "Item": 10012, "Op": 1, "Count": 4, "PartyOption": 0})")},
        {trigger("take", "", R"({"Type": 1, "Item": 10012, "Op": 0, "Count": 3, "PartyOption": 0})")}});
  ASSERT_EQ(Outcome::Success, run("give").outcome);
  const auto told = sent<RoseCommon::Packet::SrvQuestRewardItem>();
  ASSERT_EQ(1u, told.size());
  const auto slot = told[0]->get_items()[0].get_index();
  const auto item = ItemKit::at(registry(), me, slot);
  ASSERT_TRUE(registry().valid(item));
  EXPECT_EQ(4u, registry().get<Component::Item>(item).count);
  ASSERT_EQ(Outcome::Success, run("take").outcome);
  EXPECT_EQ(1u, registry().get<Component::Item>(item).count);
}

TEST_F(QuestRewards, VariablesAreChangedByTheirOperator) {
  load({{trigger("episode", "", R"({"Type": 4, "Variables": [{"Variable": 2, "VariableType": 768, "Value": 3, "Op": 6}]})")},
        {trigger("questvar", "", R"({"Type": 2, "Variables": [{"Variable": 0, "VariableType": 0, "Value": 1, "Op": 5}]})")}});
  quests().episodes[2] = 4;
  ASSERT_EQ(Outcome::Success, run("episode").outcome);
  EXPECT_EQ(7, quests().episodes[2]);
  // A quest's variable needs a selected quest.
  EXPECT_EQ(Outcome::Invalid, run("questvar").outcome);
}

TEST_F(QuestRewards, AbilitiesAreSetOrAddedAndTheClientToldWhatTheyAreNow) {
  load({{trigger("str", "", R"({"Type": 3, "Abilities": [{"Ability": 10, "Value": 30, "Op": 5}]})")},
        {trigger("pay", "", R"({"Type": 3, "Abilities": [{"Ability": 40, "Value": 400, "Op": 7}]})")},
        {trigger("overpay", "", R"({"Type": 3, "Abilities": [{"Ability": 40, "Value": 4000, "Op": 7}]})")},
        {trigger("union", "", R"({"Type": 3, "Abilities": [{"Ability": 85, "Value": 999, "Op": 6}]})")}});
  ASSERT_EQ(Outcome::Success, run("str").outcome);
  EXPECT_EQ(30, registry().get<Component::Stats>(me).str);
  const auto set = sent<RoseCommon::Packet::SrvQuestRewardSetValue>();
  ASSERT_EQ(1u, set.size());
  EXPECT_EQ(30, set[0]->get_value());
  ASSERT_EQ(Outcome::Success, run("pay").outcome);
  EXPECT_EQ(600, registry().get<Component::Inventory>(me).zuly);
  const auto added = sent<RoseCommon::Packet::SrvQuestRewardAddValue>();
  ASSERT_EQ(1u, added.size());
  EXPECT_EQ(-400, added[0]->get_value());
  // The client would let money go below zero.
  EXPECT_EQ(Outcome::Invalid, run("overpay").outcome);
  EXPECT_EQ(600, registry().get<Component::Inventory>(me).zuly);
  ASSERT_EQ(Outcome::Success, run("union").outcome);
  EXPECT_EQ(999, registry().get<Component::Faction>(me).points[4]);
}

TEST_F(QuestRewards, ExperienceAndMoneyComeByTheirEquation) {
  load({{trigger("exp", "", R"({"Type": 5, "Target": 0, "Equation": 99, "Value": 50, "Item": 0, "PartyOption": 0, "ItemOption": 0})")},
        {trigger("money", has_quest, R"({"Type": 5, "Target": 1, "Equation": 99, "Value": 250, "Item": 0, "PartyOption": 0, "ItemOption": 0})")}});
  ASSERT_EQ(Outcome::Success, run("exp").outcome);
  EXPECT_EQ(50u, registry().get<Component::Level>(me).xp);
  quests().quests[0].id = quest_id;
  ASSERT_EQ(Outcome::Success, run("money").outcome);
  EXPECT_EQ(1250, registry().get<Component::Inventory>(me).zuly);
  const auto money = sent<RoseCommon::Packet::SrvQuestRewardMoney>();
  ASSERT_EQ(1u, money.size());
  EXPECT_EQ(1250, money[0]->get_zuly());
}

TEST_F(QuestRewards, RestoreTeleportAndSwitch) {
  load({{trigger("all", "",
                 R"({"Type": 6, "HpPercent": 50, "MpPercent": 100, "PartyOption": 0},)"
                 R"({"Type": 15, "Switch": 14, "Op": 1},)"
                 R"({"Type": 7, "Zone": 2, "X": 520000, "Y": 510000, "PartyOption": 0})")}});
  registry().get<Component::Life>(me).hp = 1;
  registry().get<Component::Magic>(me).mp = 0;
  const auto ran = run("all");
  ASSERT_EQ(Outcome::Success, ran.outcome);
  EXPECT_EQ(50, registry().get<Component::Life>(me).hp);
  EXPECT_EQ(50, registry().get<Component::Magic>(me).mp);
  EXPECT_TRUE(QuestLog::switch_on(quests(), 14));
  ASSERT_TRUE(ran.teleport.has_value());
  EXPECT_EQ(2, ran.teleport->map);
  EXPECT_EQ(510000.f, ran.teleport->y);
}

TEST_F(QuestRewards, ARewardThisServerCannotGiveYetFailsTheTrigger) {
  // 023: a clan's (phase 7).
  load({{trigger("clan", "", add_quest + R"(, {"Type": 23, "Level": 1, "Op": 6})")}});
  EXPECT_EQ(Outcome::Invalid, run("clan").outcome);
  // What ran before it stays, as in the game (no rollback).
  EXPECT_TRUE(QuestLog::slot_of(quests(), quest_id).has_value());
}

TEST_F(QuestRewards, ARandomConditionRollsFromZeroToAHundred) {
  load({{trigger("lowest", R"({"Type": 10, "LowPercent": 0, "HighPercent": 0})", add_quest),
         trigger("highest", R"({"Type": 10, "LowPercent": 100, "HighPercent": 100})", add_quest)}});
  ctx.roll = [](int32_t) { return 1; };  // 1 + RANDOM(n) at its lowest
  EXPECT_EQ(Outcome::Success, run("lowest").outcome);
  ctx.roll = [](int32_t n) { return n; };  // at its highest
  EXPECT_EQ(Outcome::Success, run("highest").outcome);
}
