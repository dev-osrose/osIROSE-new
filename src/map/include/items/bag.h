#pragma once

#include "entity.h"
#include "itemdb.h"

#include <cstddef>
#include <cstdint>
#include <optional>

// Where things go in a character's bag: each kind of item has its page of
// 30 slots (equipment, consumables, materials, riding).
namespace Items {
// The first slot of the page `type` goes in.
size_t page_first(RoseCommon::ItemType type);
// Where `count` of `item` would go in `who`'s bag: a stack of the same with
// room for all of them, else the page's first free slot; none if full.
std::optional<size_t> room_for(const Registry&, Entity who, const RoseCommon::ItemDef& item, uint32_t count);
}  // namespace Items
