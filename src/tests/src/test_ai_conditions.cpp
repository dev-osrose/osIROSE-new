#include "gtest/gtest.h"

#include "components/target.h"
#include "kit/ai_kit.h"
#include "local_time.h"

// Each condition of the scripts (the original's AI_Condition.cpp): a rule with
// it sets variable 0 when it holds.

using namespace AiKit;
using Systems::Ai::Event;

namespace {
// Whether `condition` holds for `mob` on `event` with `other` and `damage`.
bool holds(Registry& registry, Entity mob, Event event = Event::Damaged, Entity other = entt::null,
           int32_t damage = 0, const Battle::Roll& roll = fixed(1)) {
  registry.get<Component::Brain>(mob).vars[0] = 0;
  Systems::Ai::react(registry, mob, event, other, damage, t0, roll);
  return var0(registry, mob) == 1;
}

Registry with(const std::string& condition) {
  return AiKit::registry(script(R"([{"On": "Damaged", "Rules": [{"Conditions": [)" + condition +
                                R"(], "Actions": )" + set_var0 + R"(}]}, {"On": "Stop", "Rules": [{"Conditions": [)" +
                                condition + R"(], "Actions": )" + set_var0 + "}]}]"));
}
}  // namespace

TEST(AiConditions, RandomHoldsForPicksBelowItsPercent) {
  auto registry = with(R"({"Type": "Random", "Percent": 30})");
  const auto mob = awake(registry, 5, 1000, 1000);
  EXPECT_TRUE(holds(registry, mob, Event::Stop, entt::null, 0, fixed(30)));   // picks 29
  EXPECT_FALSE(holds(registry, mob, Event::Stop, entt::null, 0, fixed(31)));  // picks 30
}

TEST(AiConditions, CheckHealthAtLeastOrAtMostAPercent) {
  auto registry = with(R"({"Type": "CheckHealth", "Health": 40, "More": false})");
  const auto mob = awake(registry, 5, 1000, 1000, 10, 200);
  registry.get<Component::Life>(mob).hp = 80;  // 40 %
  EXPECT_TRUE(holds(registry, mob));
  registry.get<Component::Life>(mob).hp = 79;
  EXPECT_FALSE(holds(registry, mob));

  auto low = with(R"({"Type": "CheckHealth", "Health": 40, "More": true})");
  const auto hurt = awake(low, 5, 1000, 1000, 10, 200);
  low.get<Component::Life>(hurt).hp = 80;
  EXPECT_TRUE(holds(low, hurt));
  low.get<Component::Life>(hurt).hp = 82;  // 41 %
  EXPECT_FALSE(holds(low, hurt));
}

TEST(AiConditions, CheckMoveDistanceIsHowFarFromHome) {
  auto registry = with(R"({"Type": "CheckMoveDistance", "Distance": 15})");
  const auto mob = awake(registry, 5, 1000, 1000);
  registry.get<Component::Position>(mob).x = 2499;
  EXPECT_FALSE(holds(registry, mob));
  registry.get<Component::Position>(mob).x = 2500;
  EXPECT_TRUE(holds(registry, mob));
}

TEST(AiConditions, CheckTargetDistanceToWhatItAttacks) {
  auto far = with(R"({"Type": "CheckTargetDistance", "Distance": 10, "More": false})");
  const auto mob = awake(far, 5, 1000, 1000);
  EXPECT_FALSE(holds(far, mob));  // no target
  const auto player = AiKit::player(far, 9, 2000, 1000);
  far.emplace<Component::Target>(mob, player);
  EXPECT_TRUE(holds(far, mob));
  far.get<Component::Position>(player).x = 1999;
  EXPECT_FALSE(holds(far, mob));

  auto near = with(R"({"Type": "CheckTargetDistance", "Distance": 10, "More": true})");
  const auto close = awake(near, 5, 1000, 1000);
  near.emplace<Component::Target>(close, AiKit::player(near, 9, 1500, 1000));
  EXPECT_TRUE(holds(near, close));
}

TEST(AiConditions, CheckVariableAndCheckSourceAbility) {
  auto registry = with(R"({"Type": "CheckVariable", "Variable": 2, "Value": 3, "Operator": "MoreThan"})");
  const auto mob = awake(registry, 5, 1000, 1000);
  registry.get<Component::Brain>(mob).vars[2] = 3;
  EXPECT_FALSE(holds(registry, mob));
  registry.get<Component::Brain>(mob).vars[2] = 4;
  EXPECT_TRUE(holds(registry, mob));

  auto level = with(R"({"Type": "CheckSourceAbility", "Ability": "Level", "Value": 30, "Operation": "LessThan"})");
  EXPECT_TRUE(holds(level, awake(level, 5, 1000, 1000, 29)));
  EXPECT_FALSE(holds(level, awake(level, 6, 1000, 1000, 30)));
}

TEST(AiConditions, CheckAbilityOfTheOtherWhileItHasNoTarget) {
  auto registry = with(R"({"Type": "CheckAbility", "Ability": "Level", "Value": 20, "More": false})");
  const auto mob = awake(registry, 5, 1000, 1000);
  const auto strong = AiKit::player(registry, 9, 1000, 1000, 25);
  const auto weak = AiKit::player(registry, 10, 1000, 1000, 15);
  EXPECT_TRUE(holds(registry, mob, Event::Damaged, strong));
  EXPECT_FALSE(holds(registry, mob, Event::Damaged, weak));
  registry.emplace<Component::Target>(mob, weak);
  EXPECT_FALSE(holds(registry, mob, Event::Damaged, strong));
}

TEST(AiConditions, CompareAbilityOfTheOtherWithItsTarget) {
  auto registry = with(R"({"Type": "CompareAbility", "Ability": "Attack", "More": false})");
  const auto mob = awake(registry, 5, 1000, 1000);
  const auto other = AiKit::player(registry, 9, 1000, 1000);
  const auto target = AiKit::player(registry, 10, 1000, 1000);
  registry.get<Component::BattleStats>(other).attack = 50;
  registry.get<Component::BattleStats>(target).attack = 40;
  EXPECT_FALSE(holds(registry, mob, Event::Damaged, other));  // no target
  registry.emplace<Component::Target>(mob, target);
  EXPECT_TRUE(holds(registry, mob, Event::Damaged, other));
  registry.get<Component::BattleStats>(target).attack = 50;
  EXPECT_FALSE(holds(registry, mob, Event::Damaged, other));
}

TEST(AiConditions, CheckTargetAbility) {
  auto registry = with(R"({"Type": "CheckTargetAbility", "Ability": "Defense", "Difference": 30, "More": true})");
  const auto mob = awake(registry, 5, 1000, 1000);
  const auto target = AiKit::player(registry, 9, 1000, 1000);
  registry.emplace<Component::Target>(mob, target);
  registry.get<Component::BattleStats>(target).defence = 30;
  EXPECT_TRUE(holds(registry, mob));
  registry.get<Component::BattleStats>(target).defence = 31;
  EXPECT_FALSE(holds(registry, mob));
}

TEST(AiConditions, CheckDamageOfTheHit) {
  auto registry = with(R"({"Type": "CheckDamage", "Damage": 100, "Given": false})");
  const auto mob = awake(registry, 5, 1000, 1000);
  EXPECT_TRUE(holds(registry, mob, Event::Damaged, entt::null, 100));
  EXPECT_FALSE(holds(registry, mob, Event::Damaged, entt::null, 99));
}

// Read as: its target is not the other of the event.
TEST(AiConditions, HasTargetWhenItsTargetIsNotTheOther) {
  auto registry = with(R"({"Type": "HasTarget"})");
  const auto mob = awake(registry, 5, 1000, 1000);
  const auto attacker = AiKit::player(registry, 9, 1000, 1000);
  EXPECT_TRUE(holds(registry, mob, Event::Damaged, attacker));
  registry.emplace<Component::Target>(mob, attacker);
  EXPECT_FALSE(holds(registry, mob, Event::Damaged, attacker));
  registry.replace<Component::Target>(mob, AiKit::player(registry, 10, 1000, 1000));
  EXPECT_TRUE(holds(registry, mob, Event::Damaged, attacker));
}

TEST(AiConditions, ScansFindTheCountthNearestInTheLevelWindow) {
  // Enemies within 10 m whose level is 5 below to 5 above its own (10): the
  // second one met, nearest first.
  auto registry = with(R"({"Type": "SelectNearestCharacterByType", "Distance": 10, "IsAllied": false,
                           "MinimumLevelDifference": -5, "MaxmimumLevelDifference": 5, "CharacterCount": 2})");
  const auto mob = awake(registry, 5, 1000, 1000);
  AiKit::player(registry, 9, 1500, 1000, 12);
  EXPECT_FALSE(holds(registry, mob));
  AiKit::player(registry, 10, 2100, 1000, 10);  // 11 m away
  AiKit::player(registry, 11, 1600, 1000, 16);  // 6 levels above
  awake(registry, 12, 1700, 1000);              // an ally
  EXPECT_FALSE(holds(registry, mob));
  const auto second = AiKit::player(registry, 13, 1900, 1000, 5);
  EXPECT_TRUE(holds(registry, mob));
  registry.get<Component::Life>(second).hp = 0;  // the dead do not count
  EXPECT_FALSE(holds(registry, mob));
}

TEST(AiConditions, AlliedScansCountMonsters) {
  auto registry = with(R"({"Type": "SelectNearestCharacterByCount", "Distance": 10, "IsAllied": true,
                           "MinimumLevelDifference": -100, "MaxmimumLevelDifference": 100, "CharacterCount": 2,
                           "Operation": "MoreThanOrEqualTo"})");
  const auto mob = awake(registry, 5, 1000, 1000);
  AiKit::player(registry, 9, 1100, 1000);
  awake(registry, 6, 1200, 1000);
  EXPECT_FALSE(holds(registry, mob));
  awake(registry, 7, 1300, 1000);
  EXPECT_TRUE(holds(registry, mob));
}

TEST(AiConditions, WithoutSummonsThereIsNoOwner) {
  auto none = with(R"({"Type": "CheckOwner"})");
  EXPECT_TRUE(holds(none, awake(none, 5, 1000, 1000)));
  auto target = with(R"({"Type": "CheckOwnerTarget"})");
  EXPECT_FALSE(holds(target, awake(target, 5, 1000, 1000)));
  auto other = with(R"({"Type": "SelectNPC", "NPC": 1001})");
  EXPECT_FALSE(holds(other, awake(other, 5, 1000, 1000)));
}

TEST(AiConditions, CheckDateAndTimeByTheLocalClock) {
  auto all_day = with(R"({"Type": "CheckDateAndTime", "Date": 0, "MinimumHour": 0, "MinimumMinute": 0,
                          "MaximumHour": 23, "MaximumMinute": 59})");
  EXPECT_TRUE(holds(all_day, awake(all_day, 5, 1000, 1000)));
  const auto other_day = Core::local_now().month_day == 1 ? 2 : 1;
  auto not_today = with(R"({"Type": "CheckDateAndTime", "Date": )" + std::to_string(other_day) +
                        R"(, "MinimumHour": 0, "MinimumMinute": 0, "MaximumHour": 23, "MaximumMinute": 59})");
  EXPECT_FALSE(holds(not_today, awake(not_today, 5, 1000, 1000)));
}
