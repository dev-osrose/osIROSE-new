#pragma once

#include "components/inventory.h"
#include "components/item.h"
#include "itemdb.h"
#include "kit/test_kit.h"

// Items in a character's inventory on a test registry.
namespace ItemKit {
inline constexpr uint16_t full_life = 1000;

// An item of `type` and `subtype`, number `id`.
inline RoseCommon::ItemDef def(RoseCommon::ItemType type, uint16_t subtype, uint16_t id) {
  RoseCommon::ItemDef item;
  item.type = type;
  item.subtype = subtype;
  item.id = id;
  return item;
}

// `item` in `who`'s slot `slot`, with `life` left.
inline Entity put(Registry& registry, Entity who, size_t slot, const RoseCommon::ItemDef& item,
                  uint16_t life = full_life) {
  const auto entity = registry.create();
  Component::Item made{};
  made.life = life;
  made.durability = 40;
  made.count = 1;
  registry.emplace<Component::Item>(entity, made);
  registry.emplace<RoseCommon::ItemDef>(entity, item);
  registry.get<Component::Inventory>(who).items[slot] = entity;
  return entity;
}

inline Entity at(const Registry& registry, Entity who, size_t slot) {
  return registry.get<Component::Inventory>(who).items[slot];
}
}  // namespace ItemKit
