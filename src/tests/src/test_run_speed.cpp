#include "gtest/gtest.h"

#include "combat/speed.h"
#include "combat/battle_stats.h"
#include "components/basic_info.h"
#include "components/computed_values.h"
#include "components/inventory.h"
#include "components/item.h"
#include "components/level.h"
#include "components/stats.h"
#include "dataconsts.h"
#include "kit/test_kit.h"

// How fast a player moves: the client's CUserDATA::Cal_RunSPEED, which the
// server must follow or the two disagree where a walker stops. The old
// formula added a base of 425 the client does not have.

using namespace RoseCommon;

namespace {
constexpr uint16_t full_life = 1000;
constexpr uint16_t worn_out = 0;
constexpr size_t a_bag_slot = 40;

ItemDef def(ItemType type, uint16_t id, uint16_t speed) {
  ItemDef item;
  item.type = type;
  item.id = id;
  item.move_speed = speed;
  return item;
}

Entity walker(Registry& registry, uint16_t dex) {
  using namespace Component;
  const auto entity = registry.create();
  registry.emplace<BasicInfo>(entity);
  registry.emplace<Level>(entity).level = 1;
  Stats stats{};
  stats.dex = dex;
  registry.emplace<Stats>(entity, stats);
  registry.emplace<Inventory>(entity);
  registry.emplace<ComputedValues>(entity);
  return entity;
}

void wear(Registry& registry, Entity who, size_t slot, const ItemDef& item, uint16_t life = full_life) {
  const auto entity = registry.create();
  Component::Item worn{};
  worn.life = life;
  worn.count = 1;
  registry.emplace<Component::Item>(entity, worn);
  registry.emplace<ItemDef>(entity, item);
  registry.get<Component::Inventory>(who).items[slot] = entity;
}
}  // namespace

TEST(RunSpeed, BareFeetFollowTheClientFormula) {
  auto registry = TestKit::registry();
  // (65 + 20) * (dex + 500) / 100, cut to a whole number.
  EXPECT_EQ(433, Battle::run_speed(registry, walker(registry, 10)));
  EXPECT_EQ(437, Battle::run_speed(registry, walker(registry, 15)));
  EXPECT_EQ(680, Battle::run_speed(registry, walker(registry, 300)));
}

TEST(RunSpeed, BootsReplaceTheBareFeetSpeed) {
  auto registry = TestKit::registry();
  // (70 + 20) * 510 / 100 and (90 + 20) * 510 / 100.
  const auto a = walker(registry, 10);
  wear(registry, a, EquippedPosition::BOOTS, def(ItemType::ITEM_BOOTS, 2, 70));
  EXPECT_EQ(459, Battle::run_speed(registry, a));
  const auto b = walker(registry, 10);
  wear(registry, b, EquippedPosition::BOOTS, def(ItemType::ITEM_BOOTS, 3, 90));
  EXPECT_EQ(561, Battle::run_speed(registry, b));
}

TEST(RunSpeed, ABackpackAddsItsSpeed) {
  auto registry = TestKit::registry();
  // (65 + 10 + 20) * 510 / 100, then with boots (70 + 10 + 20).
  const auto me = walker(registry, 10);
  wear(registry, me, EquippedPosition::BACKPACK, def(ItemType::ITEM_BACKPACK, 7, 10));
  EXPECT_EQ(484, Battle::run_speed(registry, me));
  wear(registry, me, EquippedPosition::BOOTS, def(ItemType::ITEM_BOOTS, 2, 70));
  EXPECT_EQ(510, Battle::run_speed(registry, me));
}

TEST(RunSpeed, WornOutOrUnwornBootsCountAsBareFeet) {
  auto registry = TestKit::registry();
  const auto a = walker(registry, 10);
  wear(registry, a, EquippedPosition::BOOTS, def(ItemType::ITEM_BOOTS, 3, 90), worn_out);
  EXPECT_EQ(433, Battle::run_speed(registry, a));
  const auto b = walker(registry, 10);
  wear(registry, b, a_bag_slot, def(ItemType::ITEM_BOOTS, 3, 90));
  EXPECT_EQ(433, Battle::run_speed(registry, b));
}

TEST(RunSpeed, DexAndSpeedFromGearCountAsInTheClient) {
  auto registry = TestKit::registry();
  // (65 + 20) * (10 + 40 + 500) / 100 = 467, and 433.5 + 30 = 463.
  auto dex = def(ItemType::ITEM_ARMOR, 5, 0);
  dex.bonuses = {{Battle::At::DEX, 40}};
  const auto a = walker(registry, 10);
  wear(registry, a, EquippedPosition::ARMOR, dex);
  EXPECT_EQ(467, Battle::run_speed(registry, a));
  auto speed = def(ItemType::ITEM_ARMOR, 6, 0);
  speed.bonuses = {{Battle::At::SPEED, 30}};
  const auto b = walker(registry, 10);
  wear(registry, b, EquippedPosition::ARMOR, speed);
  EXPECT_EQ(463, Battle::run_speed(registry, b));
  const auto c = walker(registry, 10);
  wear(registry, c, EquippedPosition::ARMOR, speed, worn_out);
  EXPECT_EQ(433, Battle::run_speed(registry, c));
}

TEST(RunSpeed, NobodyIsSlowerThanTheMinimum) {
  auto registry = TestKit::registry();
  // Boots the data gives no speed: (0 + 20) * 510 / 100 = 102.
  const auto me = walker(registry, 10);
  wear(registry, me, EquippedPosition::BOOTS, def(ItemType::ITEM_BOOTS, 9, 0));
  EXPECT_EQ(WALK_SPEED, Battle::run_speed(registry, me));
}

TEST(RunSpeed, TheMoveModePicksTheSpeed) {
  auto registry = TestKit::registry();
  const auto me = walker(registry, 10);
  auto& values = registry.get<Component::ComputedValues>(me);
  values.moveMode = MoveMode::WALK;
  EXPECT_EQ(WALK_SPEED, Battle::move_speed(registry, me));
  values.moveMode = MoveMode::RUN;
  EXPECT_EQ(433, Battle::move_speed(registry, me));
}

// On a cart: legs times engine over ten, the parts' speed bonuses on top,
// 200 without working legs and engine (an empty engine).
TEST(RunSpeed, ACartRunsOnItsLegsAndEngine) {
  auto registry = TestKit::registry();
  const auto me = walker(registry, 10);
  registry.get<Component::ComputedValues>(me).moveMode = MoveMode::DRIVE;
  EXPECT_EQ(WALK_SPEED, Battle::move_speed(registry, me));
  wear(registry, me, RidingItem::LEGS, def(ItemType::ITEM_RIDING, 501, 60));
  wear(registry, me, RidingItem::ENGINE, def(ItemType::ITEM_RIDING, 502, 90));
  EXPECT_EQ(540, Battle::move_speed(registry, me));
  auto body = def(ItemType::ITEM_RIDING, 503, 0);
  body.bonuses = {{Battle::At::SPEED, 20}};
  wear(registry, me, RidingItem::BODY, body);
  EXPECT_EQ(560, Battle::move_speed(registry, me));
  wear(registry, me, RidingItem::ENGINE, def(ItemType::ITEM_RIDING, 502, 90), worn_out);
  EXPECT_EQ(220, Battle::move_speed(registry, me));
}
