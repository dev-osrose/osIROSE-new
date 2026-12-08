#include "gtest/gtest.h"

#include "components/basic_info.h"
#include "components/computed_values.h"
#include "kit/item_kit.h"
#include "riding/riding.h"

// The riding rules.

using namespace ItemKit;
using RoseCommon::ItemType;

namespace {
constexpr uint16_t at_level = 31;  // AT_LEVEL

RoseCommon::ItemDef ride_part(uint16_t id, uint8_t index, uint16_t subtype) {
  auto made = def(ItemType::ITEM_RIDING, subtype, id);
  made.part_index = index;
  made.part_type = 21;
  return made;
}

std::shared_ptr<GameData> data() {
  auto data = std::make_shared<GameData>();
  auto body = ride_part(1, Riding::BODY, 511);
  body.cart_hp = 2500;
  auto engine = ride_part(101, Riding::ENGINE, 521);
  engine.move_speed = 100;
  engine.fuel_use = 2;
  auto legs = ride_part(201, Riding::LEGS, 531);
  legs.move_speed = 110;
  auto arms = ride_part(311, Riding::ARMS, 551);
  arms.range = 700;
  auto picky = ride_part(2, Riding::BODY, 511);
  picky.requirements = {{at_level, 50}};
  auto armour = def(ItemType::ITEM_ARMOR, 121, 9);
  for (const auto& made : {body, engine, legs, arms, picky, armour}) {
    data->items[{static_cast<uint8_t>(made.type), made.id}] = made;
  }
  return data;
}

struct Cart {
  std::unique_ptr<EntitySystem> es = TestKit::entity_system(data());
  Registry& registry = es->registry();
  Entity me = TestKit::character(*es, 501);

  Entity give(size_t slot, ItemType type, uint16_t id, uint16_t life = 1000) {
    const auto entity = put(registry, me, slot, es->game_data().items.at({static_cast<uint8_t>(type), id}));
    registry.get<Component::Item>(entity).life = life;
    return entity;
  }
  void mount_all() {
    give(Riding::first_slot + Riding::BODY, ItemType::ITEM_RIDING, 1);
    give(Riding::first_slot + Riding::ENGINE, ItemType::ITEM_RIDING, 101, 21);
    give(Riding::first_slot + Riding::LEGS, ItemType::ITEM_RIDING, 201);
  }
  void ride() { registry.get<Component::ComputedValues>(me).moveMode = RoseCommon::MoveMode::DRIVE; }
};
}  // namespace

TEST(Riding, ACartNeedsBodyEngineAndLegs) {
  Cart c;
  EXPECT_FALSE(Riding::can_ride(c.registry, c.me));
  c.mount_all();
  EXPECT_TRUE(Riding::can_ride(c.registry, c.me));
  EXPECT_EQ(101, c.registry.get<RoseCommon::ItemDef>(Riding::part(c.registry, c.me, Riding::ENGINE)).id);
  EXPECT_EQ(2500, Riding::cart_max_hp(c.registry, c.me));
}

TEST(Riding, APartGoesInItsOwnSlotIfItsNeedsAreMet) {
  Cart c;
  const auto body = c.give(102, ItemType::ITEM_RIDING, 1);
  EXPECT_TRUE(Riding::can_mount(c.registry, c.me, body, Riding::BODY));
  EXPECT_FALSE(Riding::can_mount(c.registry, c.me, body, Riding::ENGINE));
  EXPECT_FALSE(Riding::can_mount(c.registry, c.me, body, Riding::PARTS));
  EXPECT_FALSE(Riding::can_mount(c.registry, c.me, c.give(103, ItemType::ITEM_RIDING, 1, 0), Riding::BODY));
  // An empty engine goes on, to be filled up.
  EXPECT_TRUE(Riding::can_mount(c.registry, c.me, c.give(104, ItemType::ITEM_RIDING, 101, 0), Riding::ENGINE));
  EXPECT_FALSE(Riding::can_mount(c.registry, c.me, c.give(105, ItemType::ITEM_RIDING, 2), Riding::BODY));  // level 50
  EXPECT_FALSE(Riding::can_mount(c.registry, c.me, c.give(12, ItemType::ITEM_ARMOR, 9), Riding::BODY));
}

TEST(Riding, MapsRefuseCartsCastleGearOrBoth) {
  EXPECT_TRUE(Riding::refused(511, 1));
  EXPECT_FALSE(Riding::refused(511, 2));
  EXPECT_TRUE(Riding::refused(511, 3));
  EXPECT_FALSE(Riding::refused(512, 1));
  EXPECT_TRUE(Riding::refused(512, 2));
  EXPECT_FALSE(Riding::refused(511, 0));
}

TEST(Riding, TheEngineUsesItsFuelAndStopsWhenEmpty) {
  uint16_t life = 21;
  auto fuel = Riding::use_fuel(life, 2);
  EXPECT_TRUE(fuel.tell);
  EXPECT_FALSE(fuel.empty);
  EXPECT_EQ(19, life);
  fuel = Riding::use_fuel(life, 2);
  EXPECT_FALSE(fuel.tell);
  life = 2;
  fuel = Riding::use_fuel(life, 2);
  EXPECT_TRUE(fuel.tell);
  EXPECT_TRUE(fuel.empty);
  EXPECT_EQ(0, life);
}

TEST(Riding, ARiderFightsWithArmsAndFuel) {
  Cart c;
  c.mount_all();
  c.ride();
  EXPECT_FALSE(Riding::can_fight(c.registry, c.me));  // no arms
  c.give(Riding::first_slot + Riding::ARMS, ItemType::ITEM_RIDING, 311);
  EXPECT_TRUE(Riding::can_fight(c.registry, c.me));
  c.registry.get<Component::Item>(Riding::part(c.registry, c.me, Riding::ENGINE)).life = 0;
  EXPECT_FALSE(Riding::can_fight(c.registry, c.me));
  EXPECT_TRUE(Riding::out_of_fuel(c.registry, c.me));
}
