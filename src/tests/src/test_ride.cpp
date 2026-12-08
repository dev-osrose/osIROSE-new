#include "gtest/gtest.h"

#include "components/computed_values.h"
#include "components/destination.h"
#include "components/position.h"
#include "components/target.h"
#include "combat/player.h"
#include "items/consumables.h"
#include "kit/item_kit.h"
#include "mouse/mouse_cmd.h"
#include "riding/ride.h"
#include "riding/riding.h"
#include "srv_equip_item_ride.h"
#include "srv_ride_state_change.h"
#include "srv_set_item.h"
#include "srv_set_item_life.h"
#include "srv_toggle_move.h"

// Mounting parts, getting on and off, fuel and wear.

using namespace ItemKit;
using namespace RoseCommon::Packet;
using RoseCommon::ItemType;
using RoseCommon::MoveMode;

namespace {
constexpr uint16_t fuel = 317;
constexpr uint16_t refusing_map = 22;

RoseCommon::ItemDef ride_part(uint16_t id, uint8_t index, uint16_t subtype) {
  auto made = def(ItemType::ITEM_RIDING, subtype, id);
  made.part_index = index;
  made.part_type = 21;
  made.durability = 50;
  return made;
}

std::shared_ptr<GameData> data() {
  auto data = std::make_shared<GameData>();
  auto body = ride_part(1, Riding::BODY, 511);
  body.cart_hp = 2500;
  auto bigger = ride_part(3, Riding::BODY, 511);
  bigger.cart_hp = 3000;
  auto engine = ride_part(101, Riding::ENGINE, 521);
  engine.move_speed = 100;
  engine.fuel_use = 2;
  auto legs = ride_part(201, Riding::LEGS, 531);
  legs.move_speed = 110;
  auto arms = ride_part(311, Riding::ARMS, 551);
  arms.range = 700;
  auto can = def(ItemType::ITEM_CONSUMABLE, fuel, 401);
  can.is_stackable = true;
  can.add_stat_value = 50;
  for (const auto& made : {body, bigger, engine, legs, arms, can}) {
    data->items[{static_cast<uint8_t>(made.type), made.id}] = made;
  }
  data->riding_refused[refusing_map] = 1;
  return data;
}

struct Rider {
  std::unique_ptr<EntitySystem> es = TestKit::entity_system(data());
  Registry& registry = es->registry();
  Entity me = TestKit::character(*es, 501);

  Component::Item& give(size_t slot, ItemType type, uint16_t id, uint16_t life = 1000) {
    const auto entity = put(registry, me, slot, es->game_data().items.at({static_cast<uint8_t>(type), id}));
    auto& item = registry.get<Component::Item>(entity);
    item.life = life;
    item.durability = 50;
    return item;
  }
  void mount_all(uint16_t fuel_left = 21) {
    give(Riding::first_slot + Riding::BODY, ItemType::ITEM_RIDING, 1);
    give(Riding::first_slot + Riding::ENGINE, ItemType::ITEM_RIDING, 101, fuel_left);
    give(Riding::first_slot + Riding::LEGS, ItemType::ITEM_RIDING, 201);
  }
  void mount(CliEquipItemRide::EquippedPositionRide slot, uint16_t from) {
    Riding::mount_part(*es, me, CliEquipItemRide::create(slot, from));
  }
  void toggle(CliToggleMove::ToggleMove how) { Player::toggle_player_move(*es, me, CliToggleMove::create(how)); }
  MoveMode mode() { return registry.get<Component::ComputedValues>(me).moveMode; }
  Component::Item* at_slot(size_t slot) {
    const auto entity = at(registry, me, slot);
    return entity == entt::null ? nullptr : &registry.get<Component::Item>(entity);
  }
  template <typename Packet>
  std::vector<const Packet*> got(Outbox::To to = Outbox::To::Entity) {
    std::vector<const Packet*> found;
    for (const auto& m : registry.ctx<Outbox>().messages) {
      if (const auto* p = dynamic_cast<const Packet*>(m.packet.get()); p && m.to == to) found.push_back(p);
    }
    return found;
  }
  void clear() { registry.ctx<Outbox>().messages.clear(); }
};
}  // namespace

TEST(Ride, APartMountsInItsSlotAndThoseAroundSeeIt) {
  Rider r;
  r.give(102, ItemType::ITEM_RIDING, 1);
  r.mount(CliEquipItemRide::BODY, 102);
  ASSERT_TRUE(r.at_slot(Riding::first_slot + Riding::BODY));
  EXPECT_EQ(nullptr, r.at_slot(102));
  const auto set = r.got<SrvSetItem>();
  ASSERT_EQ(1u, set.size());
  EXPECT_EQ(2u, set[0]->get_items().size());
  const auto shown = r.got<SrvEquipItemRide>(Outbox::To::Nearby);
  ASSERT_EQ(1u, shown.size());
  EXPECT_EQ(1u, shown[0]->get_item().get_id());
  // Its owner sees the cart's health: its client counts it from here.
  const auto state = r.got<SrvRideStateChange>();
  ASSERT_EQ(1u, state.size());
  EXPECT_EQ(1, state[0]->get_enabled());
  EXPECT_EQ(2500, state[0]->get_max_hp());
}

TEST(Ride, OnlyARidePartOfThatSlotFromTheRidingPage) {
  Rider r;
  r.give(102, ItemType::ITEM_RIDING, 1);
  r.give(103, ItemType::ITEM_RIDING, 101);
  r.give(80, ItemType::ITEM_RIDING, 1);
  r.mount(CliEquipItemRide::ENGINE, 102);  // a body
  r.mount(CliEquipItemRide::BODY, 80);     // not the riding page
  r.mount(static_cast<CliEquipItemRide::EquippedPositionRide>(5), 103);
  EXPECT_EQ(nullptr, r.at_slot(Riding::first_slot + Riding::BODY));
  EXPECT_EQ(nullptr, r.at_slot(Riding::first_slot + Riding::ENGINE));
  EXPECT_TRUE(r.got<SrvSetItem>().empty());
}

TEST(Ride, APartComesOffIntoTheRidingPage) {
  Rider r;
  r.give(Riding::first_slot + Riding::BODY, ItemType::ITEM_RIDING, 1);
  r.mount(CliEquipItemRide::BODY, 0);
  EXPECT_EQ(nullptr, r.at_slot(Riding::first_slot + Riding::BODY));
  EXPECT_TRUE(r.at_slot(Riding::bag_first));
  ASSERT_EQ(1u, r.got<SrvRideStateChange>().size());
  EXPECT_EQ(0, r.got<SrvRideStateChange>()[0]->get_max_hp());
}

TEST(Ride, SwappingAPartFillsTheCartsHealthToWhatItsPartsGive) {
  Rider r;
  r.mount_all();
  r.give(102, ItemType::ITEM_RIDING, 3);
  r.mount(CliEquipItemRide::BODY, 102);
  EXPECT_EQ(3000, r.got<SrvRideStateChange>().back()->get_max_hp());
  EXPECT_TRUE(r.at_slot(102));  // the old body went where the new one was
}

TEST(Ride, GettingOnUsesFuelAndSpeedsUp) {
  Rider r;
  r.mount_all();
  r.toggle(CliToggleMove::DRIVE);
  EXPECT_EQ(MoveMode::DRIVE, r.mode());
  EXPECT_EQ(19, r.at_slot(Riding::first_slot + Riding::ENGINE)->life);
  ASSERT_EQ(1u, r.got<SrvSetItemLife>().size());  // its life crossed a ten
  const auto shown = r.got<SrvToggleMove>(Outbox::To::Nearby);
  ASSERT_EQ(1u, shown.size());
  EXPECT_EQ(SrvToggleMove::DRIVE, shown[0]->get_type());
  EXPECT_EQ(1100, shown[0]->get_run_speed());  // legs 110 x engine 100 / 10
  // And off again, back to running.
  r.toggle(CliToggleMove::DRIVE);
  EXPECT_EQ(MoveMode::RUN, r.mode());
  EXPECT_EQ(19, r.at_slot(Riding::first_slot + Riding::ENGINE)->life);
}

TEST(Ride, NothingToRideWithoutBodyEngineAndLegs) {
  Rider r;
  r.give(Riding::first_slot + Riding::BODY, ItemType::ITEM_RIDING, 1);
  r.give(Riding::first_slot + Riding::ENGINE, ItemType::ITEM_RIDING, 101);
  r.toggle(CliToggleMove::DRIVE);
  EXPECT_EQ(MoveMode::RUN, r.mode());
  EXPECT_TRUE(r.got<SrvToggleMove>(Outbox::To::Nearby).empty());
}

TEST(Ride, ARiderNeitherSitsRunsNorTakesPartsOff) {
  Rider r;
  r.mount_all();
  r.toggle(CliToggleMove::DRIVE);
  r.clear();
  r.toggle(CliToggleMove::SIT);
  r.toggle(CliToggleMove::RUN);
  EXPECT_EQ(MoveMode::DRIVE, r.mode());
  EXPECT_TRUE(r.got<SrvToggleMove>(Outbox::To::Nearby).empty());
  r.mount(CliEquipItemRide::LEG, 0);
  EXPECT_TRUE(r.at_slot(Riding::first_slot + Riding::LEGS));
}

TEST(Ride, AnEngineRunDryGoesNowhere) {
  Rider r;
  r.mount_all(2);
  r.toggle(CliToggleMove::DRIVE);
  EXPECT_EQ(0, r.at_slot(Riding::first_slot + Riding::ENGINE)->life);
  EXPECT_TRUE(Riding::out_of_fuel(r.registry, r.me));
  EXPECT_EQ(200, r.got<SrvToggleMove>(Outbox::To::Nearby)[0]->get_run_speed());
  Mouse::mouse_cmd(*r.es, r.me, CliMouseCmd::create(0, 520100.f, 520000.f, 0));
  EXPECT_FALSE(r.registry.all_of<Component::Destination>(r.me));
}

TEST(Ride, FuelFillsAMountedEngine) {
  Rider r;
  r.give(50, ItemType::ITEM_CONSUMABLE, 401).count = 2;
  EXPECT_FALSE(Items::use_item(*r.es, r.me, 50, Items::Clock::now()));  // no engine
  EXPECT_EQ(2u, r.at_slot(50)->count);
  r.mount_all();
  EXPECT_TRUE(Items::use_item(*r.es, r.me, 50, Items::Clock::now()));
  EXPECT_EQ(521, r.at_slot(Riding::first_slot + Riding::ENGINE)->life);
  EXPECT_EQ(1u, r.at_slot(50)->count);
  EXPECT_TRUE(Riding::refuel(r.registry, r.me, 100));
  EXPECT_EQ(Riding::max_fuel, r.at_slot(Riding::first_slot + Riding::ENGINE)->life);
}

TEST(Ride, AMapThatRefusesCartsEndsTheRide) {
  Rider r;
  r.mount_all();
  r.toggle(CliToggleMove::DRIVE);
  r.clear();
  Riding::arrive(r.registry, r.me);  // a map that takes carts
  EXPECT_EQ(MoveMode::DRIVE, r.mode());
  r.registry.get<Component::Position>(r.me).map = refusing_map;
  Riding::arrive(r.registry, r.me);
  EXPECT_EQ(MoveMode::RUN, r.mode());
  EXPECT_TRUE(r.registry.ctx<Outbox>().messages.empty());
  // Nor may it get on there.
  r.toggle(CliToggleMove::DRIVE);
  EXPECT_EQ(MoveMode::RUN, r.mode());
}

TEST(Ride, GettingOnEndsAFight) {
  Rider r;
  r.mount_all();
  r.registry.emplace<Component::Target>(r.me, r.me);
  r.toggle(CliToggleMove::DRIVE);
  EXPECT_FALSE(r.registry.all_of<Component::Target>(r.me));
}

TEST(Ride, ASwingFromTheCartUsesFuelAndWearsTheArms) {
  Rider r;
  r.mount_all();
  r.give(Riding::first_slot + Riding::ARMS, ItemType::ITEM_RIDING, 311);
  r.toggle(CliToggleMove::DRIVE);  // 21 -> 19
  Riding::wear_cart(r.registry, r.me, [](int32_t) { return 649; });  // 649 < 650: no wear
  EXPECT_EQ(17, r.at_slot(Riding::first_slot + Riding::ENGINE)->life);
  EXPECT_EQ(1000, r.at_slot(Riding::first_slot + Riding::ARMS)->life);
  Riding::wear_cart(r.registry, r.me, [](int32_t) { return 650; });
  EXPECT_EQ(999, r.at_slot(Riding::first_slot + Riding::ARMS)->life);
}

TEST(Ride, AHitWearsTheBodyTheLegsOrTheArms) {
  Rider r;
  r.mount_all();
  r.give(Riding::first_slot + Riding::ARMS, ItemType::ITEM_RIDING, 311);
  const auto rolls = [](int32_t pick, int32_t chance) {
    return [pick, chance](int32_t n) { return n == 400 ? pick : chance; };
  };
  const auto life = [&r](size_t index) { return r.at_slot(Riding::first_slot + index)->life; };
  // 1 + RANDOM(120) - (50 + 10 - 100 x 0.1) >= 0 from a roll of 50.
  Riding::wear_cart_parts(r.registry, r.me, 100, rolls(101, 120));  // three in four: nothing
  Riding::wear_cart_parts(r.registry, r.me, 100, rolls(100, 49));   // short of 50
  EXPECT_EQ(1000, life(Riding::BODY));
  Riding::wear_cart_parts(r.registry, r.me, 100, rolls(51, 50));
  EXPECT_EQ(999, life(Riding::BODY));
  Riding::wear_cart_parts(r.registry, r.me, 100, rolls(21, 50));
  EXPECT_EQ(999, life(Riding::LEGS));
  Riding::wear_cart_parts(r.registry, r.me, 100, rolls(20, 50));
  EXPECT_EQ(999, life(Riding::ARMS));
}
