#include "gtest/gtest.h"

#include "items/slots.h"

#include <entt.hpp>

// Slot numbers in CliDropItem, CliEquipItem and CliCraftEnhanceReq are the
// client's. Before these checks, an empty slot or one past the end reached
// get_component on entt::null (an assertion in Debug, undefined behaviour in
// Release): any player could take a map server down with one packet.

namespace {
struct Bag {
  entt::registry registry;
  Component::Inventory inv;

  Entity put(size_t slot) {
    const Entity e = registry.create();
    inv.items[slot] = e;
    return e;
  }
};
}  // namespace

TEST(ItemSlots, BagSlotsAreTwelveToOneThirtyOne) {
  EXPECT_FALSE(Items::is_bag_slot(0));
  EXPECT_FALSE(Items::is_bag_slot(11));  // the last equipment slot
  EXPECT_TRUE(Items::is_bag_slot(12));
  EXPECT_TRUE(Items::is_bag_slot(131));
  EXPECT_FALSE(Items::is_bag_slot(132));  // the first bullet slot
  EXPECT_FALSE(Items::is_bag_slot(RoseCommon::MAX_ITEMS));
  EXPECT_FALSE(Items::is_bag_slot(65535));
}

TEST(ItemSlots, ItemInSlotIsNullPastTheEnd) {
  Bag bag;
  // 140 is one past the end: the old drop check (index > size) let it through.
  EXPECT_TRUE(Items::item_in_slot(bag.inv, RoseCommon::MAX_ITEMS) == entt::null);
  EXPECT_TRUE(Items::item_in_slot(bag.inv, 65535) == entt::null);
}

TEST(ItemSlots, ItemInSlotIsNullForEmptyAndZero) {
  Bag bag;
  bag.put(0);  // slot 0 is never an item slot, even if something sits there
  EXPECT_TRUE(Items::item_in_slot(bag.inv, 0) == entt::null);
  EXPECT_TRUE(Items::item_in_slot(bag.inv, 20) == entt::null);
}

TEST(ItemSlots, ItemInSlotFindsTheItem) {
  Bag bag;
  const Entity sword = bag.put(7);
  const Entity potion = bag.put(139);
  EXPECT_TRUE(Items::item_in_slot(bag.inv, 7) == sword);
  EXPECT_TRUE(Items::item_in_slot(bag.inv, 139) == potion);
}
