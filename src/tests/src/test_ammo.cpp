#include "gtest/gtest.h"

#include "items/ammo.h"
#include "kit/item_kit.h"
#include "srv_equip_projectile.h"
#include "srv_set_item.h"

// Ammunition.

using namespace ItemKit;
using namespace RoseCommon::Packet;
using RoseCommon::ItemType;

namespace {
constexpr size_t arrows = Items::first_shot_slot, bullets = Items::first_shot_slot + 1;

std::shared_ptr<GameData> data() {
  auto data = std::make_shared<GameData>();
  for (auto made : {def(ItemType::ITEM_ETC, 431, 21), def(ItemType::ITEM_ETC, 431, 22), def(ItemType::ITEM_ETC, 432, 31),
                    def(ItemType::ITEM_ETC, 423, 41)}) {
    made.is_stackable = true;
    data->items[{static_cast<uint8_t>(made.type), made.id}] = made;
  }
  for (const auto& made : {def(ItemType::ITEM_WEAPON_R, 231, 1), def(ItemType::ITEM_WEAPON_R, 211, 2)}) {
    data->items[{static_cast<uint8_t>(made.type), made.id}] = made;
  }
  return data;
}

struct Archer {
  std::unique_ptr<EntitySystem> es = TestKit::entity_system(data());
  Registry& registry = es->registry();
  Entity me = TestKit::character(*es, 501);

  Component::Item& give(size_t slot, ItemType type, uint16_t id, uint32_t count = 1) {
    const auto entity = put(registry, me, slot, es->game_data().items.at({static_cast<uint8_t>(type), id}));
    auto& item = registry.get<Component::Item>(entity);
    item.count = count;
    return item;
  }
  void equip(uint16_t shot, uint16_t from) {
    CliEquipProjectile::ProjectileTypeAndIndex projectile;
    projectile.set_type(shot);
    projectile.set_index(from);
    Items::equip_projectile(*es, me, CliEquipProjectile::create(projectile));
  }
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
};
}  // namespace

TEST(Ammo, ArrowsGoFromTheBagIntoTheirSlotAndOthersSeeThem) {
  Archer a;
  a.give(72, ItemType::ITEM_ETC, 21, 50);
  a.equip(0, 72);
  ASSERT_TRUE(a.at_slot(arrows));
  EXPECT_EQ(50u, a.at_slot(arrows)->count);
  EXPECT_EQ(nullptr, a.at_slot(72));
  ASSERT_EQ(1u, a.got<SrvSetItem>().size());
  EXPECT_EQ(2u, a.got<SrvSetItem>()[0]->get_items().size());
  const auto shown = a.got<SrvEquipProjectile>(Outbox::To::Nearby);
  ASSERT_EQ(1u, shown.size());
  EXPECT_EQ(0, shown[0]->get_projectile().get_type());
  EXPECT_EQ(21, shown[0]->get_projectile().get_id());
}

TEST(Ammo, OnlyItsOwnKindGoesInASlot) {
  Archer a;
  a.give(72, ItemType::ITEM_ETC, 31, 50);  // bullets
  a.equip(0, 72);
  a.equip(3, 72);
  EXPECT_EQ(nullptr, a.at_slot(arrows));
  a.equip(1, 72);
  EXPECT_TRUE(a.at_slot(bullets));
  EXPECT_TRUE(Items::fits_shot(2, 423));
  EXPECT_FALSE(Items::fits_shot(2, 431));
}

TEST(Ammo, TheSameMergesUpToAStackAndAnotherIsSwapped) {
  Archer a;
  a.give(arrows, ItemType::ITEM_ETC, 21, 990);
  a.give(72, ItemType::ITEM_ETC, 21, 20);
  a.equip(0, 72);
  EXPECT_EQ(999u, a.at_slot(arrows)->count);
  EXPECT_EQ(11u, a.at_slot(72)->count);  // what is left stays in the bag
  a.give(73, ItemType::ITEM_ETC, 22, 5);
  a.equip(0, 73);
  EXPECT_EQ(5u, a.at_slot(arrows)->count);
  EXPECT_EQ(999u, a.at_slot(73)->count);
}

TEST(Ammo, SlotZeroPutsThemBackInTheBag) {
  Archer a;
  a.give(arrows, ItemType::ITEM_ETC, 21, 50);
  a.equip(0, 0);
  EXPECT_EQ(nullptr, a.at_slot(arrows));
  EXPECT_EQ(50u, a.at_slot(72)->count);
  EXPECT_EQ(0, a.got<SrvEquipProjectile>(Outbox::To::Nearby)[0]->get_projectile().get_id());
}

TEST(Ammo, ABowsSwingUsesItsArrowsAndTheLastOneIsSeenGone) {
  Archer a;
  EXPECT_TRUE(Items::use_shots(a.registry, a.me, 1));  // bare hands shoot nothing
  a.give(RoseCommon::EquippedPosition::WEAPON_R, ItemType::ITEM_WEAPON_R, 1);
  EXPECT_FALSE(Items::has_shots(a.registry, a.me, 1));
  EXPECT_FALSE(Items::use_shots(a.registry, a.me, 1));  // no arrows: no swing
  a.give(arrows, ItemType::ITEM_ETC, 21, 2);
  EXPECT_TRUE(Items::has_shots(a.registry, a.me, 2));
  EXPECT_FALSE(Items::use_shots(a.registry, a.me, 3));
  EXPECT_EQ(2u, a.at_slot(arrows)->count);
  EXPECT_TRUE(Items::use_shots(a.registry, a.me, 1));
  EXPECT_EQ(1u, a.at_slot(arrows)->count);
  EXPECT_TRUE(a.got<SrvEquipProjectile>(Outbox::To::Nearby).empty());
  EXPECT_TRUE(Items::use_shots(a.registry, a.me, 1));
  EXPECT_EQ(nullptr, a.at_slot(arrows));
  const auto gone = a.got<SrvEquipProjectile>(Outbox::To::Nearby);
  ASSERT_EQ(1u, gone.size());
  EXPECT_EQ(0, gone[0]->get_projectile().get_id());
}

TEST(Ammo, ASwordNeedsNoShots) {
  Archer a;
  a.give(RoseCommon::EquippedPosition::WEAPON_R, ItemType::ITEM_WEAPON_R, 2);
  EXPECT_TRUE(Items::has_shots(a.registry, a.me, 1));
  EXPECT_TRUE(Items::use_shots(a.registry, a.me, 1));
}
