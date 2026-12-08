#pragma once

#include "components/item.h"
#include "entity.h"
#include "itemdb.h"

#include <cstddef>
#include <optional>

// Putting equipment on and taking it off (classUSER::Change_EQUIP_ITEM).
// Slots 1 to 11 are worn; equipment comes from and goes back to the bag's
// equipment page (12 to 41).
namespace Items {
constexpr size_t first_worn = 1;
constexpr size_t last_worn = 11;
constexpr size_t equipment_page_first = 12;
constexpr size_t equipment_page_last = 41;

// The slot an item is worn in (tagBaseITEM::GetEquipPOS), if any.
std::optional<size_t> worn_slot(const RoseCommon::ItemDef& item);

// A weapon held in both hands: every two-handed kind (221 to 255) but the
// one-handed wand (242).
bool two_handed(const RoseCommon::ItemDef& item);

// Check_EquipCondition: the item has life left, `wearer`'s job is in its job
// set, and `wearer` has every ability it requires.
bool may_wear(const Registry& registry, Entity wearer, const Component::Item& item, const RoseCommon::ItemDef& def);
}  // namespace Items
