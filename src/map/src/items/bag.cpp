#include "items/bag.h"

#include "components/inventory.h"
#include "components/item.h"
#include "dataconsts.h"

namespace Items {
size_t page_first(RoseCommon::ItemType type) {
  using RoseCommon::ItemType;
  const size_t page = type < ItemType::ITEM_CONSUMABLE      ? 0
                      : type == ItemType::ITEM_CONSUMABLE   ? 1
                      : type == ItemType::ITEM_RIDING       ? 3
                                                            : 2;
  return RoseCommon::EquippedPosition::MAX_EQUIP_ITEMS + RoseCommon::TAB_SIZE * page;
}

std::optional<size_t> room_for(const Registry& registry, Entity who, const RoseCommon::ItemDef& item, uint32_t count) {
  const auto& items = registry.get<Component::Inventory>(who).items;
  const size_t first = page_first(item.type);
  std::optional<size_t> free;
  for (size_t slot = first; slot < first + RoseCommon::TAB_SIZE; ++slot) {
    const auto held = items[slot];
    if (held == entt::null) {
      if (!free) free = slot;
      continue;
    }
    const auto& def = registry.get<RoseCommon::ItemDef>(held);
    if (item.is_stackable && def.type == item.type && def.id == item.id &&
        registry.get<Component::Item>(held).count + count <= RoseCommon::MAX_STACK) {
      return slot;
    }
  }
  return free;
}
}  // namespace Items
