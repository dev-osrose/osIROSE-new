#include "quests/give_items.h"

#include "components/inventory.h"
#include "components/item.h"
#include "entity_system.h"
#include "items/bag.h"
#include "outbox.h"
#include "srv_quest_reward_item.h"

#include <algorithm>

namespace QuestItems {
namespace {
constexpr int32_t type_factor = 1000;
constexpr size_t last_worn = 11;

// The bag slot holding an item of `type` and `id`; none without one.
std::optional<size_t> find(const Registry& registry, Entity entity, uint8_t type, uint16_t id) {
  const auto& items = registry.get<Component::Inventory>(entity).items;
  for (size_t slot = last_worn + 1; slot < items.size(); ++slot) {
    if (!registry.valid(items[slot])) continue;
    const auto& def = registry.get<RoseCommon::ItemDef>(items[slot]);
    if (def.type == type && def.id == id) return slot;
  }
  return std::nullopt;
}
}  // namespace

std::optional<std::pair<uint8_t, uint16_t>> split(int32_t code) {
  const auto type = code / type_factor;
  if (type <= 0 || type > UINT8_MAX) return std::nullopt;
  return std::pair{static_cast<uint8_t>(type), static_cast<uint16_t>(code % type_factor)};
}

void quest_add(Component::Quest& quest, uint16_t id, uint32_t count) {
  auto stack = std::ranges::find_if(quest.items, [id](const auto& i) { return i.type != 0 && i.id == id; });
  if (stack != quest.items.end()) {
    stack->count = std::min(stack->count + count, RoseCommon::MAX_STACK);
    return;
  }
  auto free = std::ranges::find(quest.items, uint8_t{0}, &Component::QuestItem::type);
  if (free != quest.items.end()) *free = {quest_item, id, count};
}

bool quest_take(Component::Quest& quest, uint16_t id, uint32_t count) {
  auto stack = std::ranges::find_if(quest.items, [id](const auto& i) { return i.type != 0 && i.id == id; });
  if (stack == quest.items.end()) return false;
  if (stack->count > count) {
    stack->count -= count;
  } else {
    *stack = {};
  }
  return true;
}

bool take(EntitySystem& es, Entity entity, uint8_t type, uint16_t id, uint32_t count) {
  auto& registry = es.registry();
  const auto slot = find(registry, entity, type, id);
  if (!slot) return false;
  auto& items = registry.get<Component::Inventory>(entity).items;
  auto& item = registry.get<Component::Item>(items[*slot]);
  if (registry.get<RoseCommon::ItemDef>(items[*slot]).is_stackable && item.count > count) {
    item.count -= count;
  } else {
    es.delete_entity(items[*slot]);
    items[*slot] = entt::null;
  }
  return true;
}

bool give(EntitySystem& es, Entity entity, uint8_t type, uint16_t id, uint32_t count) {
  using RoseCommon::Packet::SrvQuestRewardItem;
  auto& registry = es.registry();
  const auto* def = es.game_data().item(type, id);
  if (!def) return false;
  count = def->is_stackable ? std::clamp(count, 1u, RoseCommon::MAX_STACK) : 1;
  const auto slot = Items::room_for(registry, entity, *def, count);
  if (!slot) return false;
  auto& items = registry.get<Component::Inventory>(entity).items;
  if (registry.valid(items[*slot])) {
    registry.get<Component::Item>(items[*slot]).count += count;
  } else {
    items[*slot] = es.create_item(type, id, count);
  }
  SrvQuestRewardItem::IndexAndItem told;
  told.set_index(static_cast<uint8_t>(*slot));
  told.set_item(es.item_to_item<SrvQuestRewardItem>(items[*slot]));
  auto packet = SrvQuestRewardItem::create();
  packet.add_items(told);
  registry.ctx<Outbox>().send(Outbox::To::Entity, entity, std::move(packet));
  return true;
}
}  // namespace QuestItems
