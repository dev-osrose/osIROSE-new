#pragma once

#include "components/inventory.h"
#include "dataconsts.h"

#include <cstddef>

// Slot numbers in item packets come straight from the client. These checks run
// before any of them indexes Component::Inventory::items or reaches
// get_component on what it finds there.
namespace Items {

// The 120 bag slots (12..131), after the equipment and before the bullets.
constexpr bool is_bag_slot(size_t slot) {
    return slot >= RoseCommon::EquippedPosition::MAX_EQUIP_ITEMS
        && slot < RoseCommon::EquippedPosition::MAX_EQUIP_ITEMS + RoseCommon::MAX_INVENTORY;
}

// The item in `slot`, or entt::null when the slot is empty or does not exist.
inline Entity item_in_slot(const Component::Inventory& inv, size_t slot) {
    if (slot == 0 || slot >= inv.items.size()) {
        return entt::null;
    }
    return inv.items[slot];
}

}  // namespace Items
