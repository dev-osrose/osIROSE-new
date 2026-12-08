#include "gtest/gtest.h"

#include "ai_data.h"

#include <filesystem>
#include <fstream>

// ai_db.json as the converter exports it.

using Ai::Action;
using Ai::Condition;
using Ai::Event;

namespace {
const char* rows = R"([
  {"Id": 7, "File": "3DDATA\\AI\\x.aip", "IdleInterval": 3, "DamageRate": 20, "Patterns": [
    {"On": "Created", "Rules": [{"Conditions": [{"Type": "Random", "Percent": 30}],
                                  "Actions": [{"Type": "PerformEmotion", "Emotion": 5}]}]},
    {"On": "Damaged", "Rules": [
      {"Conditions": [{"Type": "CheckHealth", "Health": 10, "More": true},
                      {"Type": "SelectNearestCharacterByType", "Distance": 12, "IsAllied": true,
                       "MinimumLevelDifference": -10, "MaxmimumLevelDifference": 5, "CharacterCount": 2},
                      {"Type": "CheckVariable", "Variable": 3, "Value": 9, "Operator": "LessThanOrEqualTo"},
                      {"Type": "CheckDateAndTime", "Date": 0, "MinimumHour": 11, "MinimumMinute": 15,
                       "MaximumHour": 12, "MaximumMinute": 0}],
       "Actions": [{"Type": "SetAIVariable", "Variable": 3, "Value": 2, "Operator": "Minus"},
                   {"Type": "HaltActions"}]},
      {"Conditions": null, "Actions": null}]},
    {"On": "Pattern6", "Rules": [{"Conditions": [], "Actions": [{"Type": "HaltActions"}]}]}
  ]},
  {"Id": 8, "IdleInterval": 1, "DamageRate": 0, "Patterns": null}
])";
}  // namespace

TEST(AiData, ReadsAScriptsRulesByEvent) {
  const auto scripts = Ai::scripts_from_json(nlohmann::json::parse(rows));
  ASSERT_EQ(2u, scripts.size());
  const auto& script = scripts.at(7);
  EXPECT_EQ(3u, script.idle_interval);
  EXPECT_EQ(20u, script.damage_rate);
  ASSERT_EQ(1u, script.on(Event::Created).size());
  EXPECT_EQ(Condition::Type::Random, script.on(Event::Created)[0].conditions[0].type);
  EXPECT_EQ(30, script.on(Event::Created)[0].conditions[0].value);
  EXPECT_EQ(Action::Type::PerformEmotion, script.on(Event::Created)[0].actions[0].type);
  EXPECT_EQ(5, script.on(Event::Created)[0].actions[0].value);
  EXPECT_TRUE(script.on(Event::Stop).empty());
  EXPECT_TRUE(scripts.at(8).on(Event::Created).empty());
}

TEST(AiData, ReadsEachConditionsFields) {
  const auto scripts = Ai::scripts_from_json(nlohmann::json::parse(rows));
  const auto& rules = scripts.at(7).on(Event::Damaged);
  ASSERT_EQ(2u, rules.size());
  const auto& c = rules[0].conditions;
  ASSERT_EQ(4u, c.size());
  EXPECT_EQ(Condition::Type::CheckHealth, c[0].type);
  EXPECT_EQ(10, c[0].value);
  EXPECT_TRUE(c[0].more);
  EXPECT_EQ(Condition::Type::SelectNearestCharacterByType, c[1].type);
  EXPECT_EQ(12, c[1].value);
  EXPECT_TRUE(c[1].allied);
  EXPECT_EQ(-10, c[1].min_level_difference);
  EXPECT_EQ(5, c[1].max_level_difference);
  EXPECT_EQ(2, c[1].count);
  EXPECT_EQ(Condition::Type::CheckVariable, c[2].type);
  EXPECT_EQ(3, c[2].variable);
  EXPECT_EQ(9, c[2].value);
  EXPECT_EQ(Ai::Compare::LessThanOrEqualTo, c[2].compare);
  EXPECT_EQ(Condition::Type::CheckDateAndTime, c[3].type);
  EXPECT_EQ(11 * 60 + 15, c[3].from_minute);
  EXPECT_EQ(12 * 60, c[3].to_minute);

  const auto& a = rules[0].actions;
  ASSERT_EQ(2u, a.size());
  EXPECT_EQ(Action::Type::SetAIVariable, a[0].type);
  EXPECT_EQ(3, a[0].variable);
  EXPECT_EQ(2, a[0].value);
  EXPECT_EQ(Ai::Operation::Minus, a[0].operation);
  EXPECT_EQ(Action::Type::HaltActions, a[1].type);

  // null lists read as empty: a rule that always holds and does nothing.
  EXPECT_TRUE(rules[1].conditions.empty());
  EXPECT_TRUE(rules[1].actions.empty());
}

TEST(AiData, WhatThisServerDoesNotDoYetIsOther) {
  const auto scripts = Ai::scripts_from_json(nlohmann::json::parse(R"([{"Id": 1, "Patterns": [
    {"On": "Stop", "Rules": [{"Conditions": [{"Type": "SelectNPC", "NPC": 1001},
                                             {"Type": "CheckDamage", "Damage": 5, "Given": true}],
                              "Actions": [{"Type": "TransformIntoMonster", "Monster": 3}]}]}]}])"));
  const auto& rule = scripts.at(1).on(Event::Stop)[0];
  EXPECT_EQ(Condition::Type::Other, rule.conditions[0].type);
  EXPECT_EQ(Condition::Type::Other, rule.conditions[1].type);  // damage given is never checked
  EXPECT_EQ(Action::Type::Other, rule.actions[0].type);
}

TEST(AiData, ComparisonsAsTheScriptsMeanThem) {
  EXPECT_TRUE(Ai::holds(Ai::Compare::Equal, 3, 3));
  EXPECT_TRUE(Ai::holds(Ai::Compare::MoreThan, 4, 3));
  EXPECT_FALSE(Ai::holds(Ai::Compare::MoreThan, 3, 3));
  EXPECT_TRUE(Ai::holds(Ai::Compare::MoreThanOrEqualTo, 3, 3));
  EXPECT_TRUE(Ai::holds(Ai::Compare::LessThan, 2, 3));
  EXPECT_TRUE(Ai::holds(Ai::Compare::LessThanOrEqualTo, 3, 3));
  EXPECT_TRUE(Ai::holds(Ai::Compare::DoesntEqual, 2, 3));
}

TEST(AiData, NoFileNoScripts) {
  const auto dir = std::filesystem::temp_directory_path() / "osirose_ai_none";
  std::filesystem::create_directories(dir);
  std::filesystem::remove(dir / "ai_db.json");
  EXPECT_TRUE(Ai::load_scripts(dir).empty());
  std::ofstream(dir / "ai_db.json") << rows;
  EXPECT_EQ(2u, Ai::load_scripts(dir).size());
}

TEST(AiData, ReadsTheMoves) {
  const auto scripts = Ai::scripts_from_json(nlohmann::json::parse(R"([{"Id": 1, "Patterns": [
    {"On": "Stop", "Rules": [{"Conditions": [], "Actions": [
      {"Type": "MoveToRandomPosition", "Distance": 4, "IsRunning": false},
      {"Type": "MoveAwayFromTarget", "Distance": 5, "IsRunning": true},
      {"Type": "RunAway", "Distance": 3}]}]}]}])"));
  const auto& a = scripts.at(1).on(Event::Stop)[0].actions;
  ASSERT_EQ(3u, a.size());
  EXPECT_EQ(Action::Type::MoveToRandomPosition, a[0].type);
  EXPECT_EQ(4, a[0].value);
  EXPECT_FALSE(a[0].running);
  EXPECT_EQ(Action::Type::MoveAwayFromTarget, a[1].type);
  EXPECT_TRUE(a[1].running);
  EXPECT_EQ(Action::Type::RunAway, a[2].type);
  EXPECT_EQ(3, a[2].value);
  EXPECT_TRUE(a[2].running);  // always runs
}

TEST(AiData, ReadsTheAttacks) {
  const auto scripts = Ai::scripts_from_json(nlohmann::json::parse(R"([{"Id": 1, "Patterns": [
    {"On": "Stop", "Rules": [{"Conditions": [], "Actions": [
      {"Type": "AttackNearestCharacterDuplicate"},
      {"Type": "MoveToNearbyCharacterByAbility", "Distance": 15, "Ability": "Attack", "More": true},
      {"Type": "AttackTargetUsingNumberOfMonsters", "Distance": 20, "Count": 3}]}]}]}])"));
  const auto& a = scripts.at(1).on(Event::Stop)[0].actions;
  ASSERT_EQ(3u, a.size());
  EXPECT_EQ(Action::Type::AttackNearestCharacter, a[0].type);
  EXPECT_EQ(Action::Type::MoveToNearbyCharacterByAbility, a[1].type);
  EXPECT_EQ(15, a[1].value);
  EXPECT_EQ(Ai::Ability::Attack, a[1].ability);
  EXPECT_TRUE(a[1].more);
  EXPECT_EQ(Action::Type::AttackTargetUsingNumberOfMonsters, a[2].type);
  EXPECT_EQ(20, a[2].value);
  EXPECT_EQ(3, a[2].count);
}

TEST(AiData, ReadsThePkFlag) {
  const auto scripts = Ai::scripts_from_json(nlohmann::json::parse(R"([{"Id": 1, "Patterns": [
    {"On": "Stop", "Rules": [{"Conditions": [], "Actions": [
      {"Type": "SetPlayerKillFlag", "Map": 6, "IsEnabled": true}]}]}]}])"));
  const auto& a = scripts.at(1).on(Event::Stop)[0].actions[0];
  EXPECT_EQ(Action::Type::SetPlayerKillFlag, a.type);
  EXPECT_EQ(6, a.value);
  EXPECT_TRUE(a.more);
}
