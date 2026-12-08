#include "items/inventory.h"
#include "items/wearing.h"

#include "combat/battle_stats.h"
#include "combat/speed.h"
#include "combat/swing.h"
#include "components/basic_info.h"
#include "components/inventory.h"
#include "entity_system.h"
#include "outbox.h"
#include "srv_equip_item.h"
#include "srv_set_item.h"

#include <utility>
#include <vector>

// PAKCS_EQUIP_ITEM for the worn slots (classUSER::Change_EQUIP_ITEM).
namespace Items {
namespace {
using RoseCommon::EquippedPosition;
using namespace RoseCommon::Packet;

Entity at(const Registry& registry, Entity entity, size_t slot) {
  return registry.get<Component::Inventory>(entity).items[slot];
}

std::optional<size_t> free_equipment_slot(const Registry& registry, Entity entity) {
  for (size_t slot = equipment_page_first; slot <= equipment_page_last; ++slot) {
    if (at(registry, entity, slot) == entt::null) return slot;
  }
  return std::nullopt;
}

// The player gets the changed slots; everyone in view what it wears in
// `worn` slots and its speeds.
void show(EntitySystem& es, Entity entity, const std::vector<size_t>& changed, const std::vector<size_t>& worn) {
  auto& registry = es.registry();
  auto& outbox = registry.ctx<Outbox>();
  Battle::refresh(registry, entity);
  auto set = SrvSetItem::create();
  for (const auto slot : changed) {
    SrvSetItem::IndexAndItem index;
    index.set_index(slot);
    index.set_item(es.item_to_item<SrvSetItem>(at(registry, entity, slot)));
    set.add_items(index);
  }
  outbox.send(Outbox::To::Entity, entity, std::move(set));
  const auto id = registry.get<Component::BasicInfo>(entity).id;
  const auto run = static_cast<int16_t>(Battle::base_run_speed(registry, entity));
  for (const auto slot : worn) {
    auto shown = SrvEquipItem::create(id, static_cast<int16_t>(slot),
                                      es.item_to_equipped<SrvEquipItem>(at(registry, entity, slot)));
    shown.set_move_speed(run);
    outbox.send(Outbox::To::Nearby, entity, std::move(shown));
  }
  Battle::show_speeds(registry, entity);
}
}  // namespace

ReturnValue wear(EntitySystem& es, Entity entity, size_t worn, size_t from) {
  auto& registry = es.registry();
  if (worn < first_worn || worn > last_worn || from < equipment_page_first || from > equipment_page_last) {
    return ReturnValue::WRONG_INDEX;
  }
  const auto item = at(registry, entity, from);
  if (item == entt::null) return ReturnValue::WRONG_INDEX;
  const auto& def = registry.get<RoseCommon::ItemDef>(item);
  if (worn_slot(def) != worn || !may_wear(registry, entity, registry.get<Component::Item>(item), def)) {
    return ReturnValue::REQUIREMENTS_NOT_MET;
  }
  // Nothing in the left hand goes with a two-handed weapon.
  const auto right = at(registry, entity, EquippedPosition::WEAPON_R);
  if (worn == EquippedPosition::WEAPON_L && right != entt::null &&
      two_handed(registry.get<RoseCommon::ItemDef>(right))) {
    return ReturnValue::REQUIREMENTS_NOT_MET;
  }
  auto& items = registry.get<Component::Inventory>(entity).items;
  std::vector<size_t> changed{worn, from};
  std::vector<size_t> shown{worn};
  // A two-handed weapon puts away what the left hand holds.
  if (two_handed(def) && items[EquippedPosition::WEAPON_L] != entt::null) {
    const auto free = free_equipment_slot(registry, entity);
    if (!free) return ReturnValue::NO_SPACE;
    std::swap(items[EquippedPosition::WEAPON_L], items[*free]);
    changed.insert(changed.end(), {EquippedPosition::WEAPON_L, *free});
    shown.push_back(EquippedPosition::WEAPON_L);
  }
  std::swap(items[worn], items[from]);
  show(es, entity, changed, shown);
  return ReturnValue::OK;
}

ReturnValue take_off(EntitySystem& es, Entity entity, size_t worn) {
  auto& registry = es.registry();
  if (worn < first_worn || worn > last_worn) return ReturnValue::WRONG_INDEX;
  const auto item = at(registry, entity, worn);
  if (item == entt::null) return ReturnValue::WRONG_INDEX;
  // No room in the bag: it stays on.
  const auto to = get_first_available_spot(es, entity, item);
  if (to == 0) return ReturnValue::NO_SPACE;
  auto& items = registry.get<Component::Inventory>(entity).items;
  std::swap(items[worn], items[to]);
  show(es, entity, {to, worn}, {worn});
  return ReturnValue::OK;
}
}  // namespace Items
