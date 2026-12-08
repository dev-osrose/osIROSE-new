#include "riding/riding.h"

#include "combat/battle_stats.h"
#include "combat/weight.h"
#include "components/basic_info.h"
#include "components/computed_values.h"
#include "components/inventory.h"
#include "components/item.h"
#include "game_data.h"

#include <algorithm>

using namespace RoseCommon;

namespace Riding {
bool riding(const Registry& registry, Entity entity) {
  return registry.get<Component::ComputedValues>(entity).moveMode == MoveMode::DRIVE;
}

Entity part(const Registry& registry, Entity entity, size_t index) {
  if (index >= PARTS) return entt::null;
  const auto item = registry.get<Component::Inventory>(entity).items[first_slot + index];
  if (item == entt::null || registry.get<ItemDef>(item).type != ItemType::ITEM_RIDING) return entt::null;
  return item;
}

bool can_mount(const Registry& registry, Entity who, Entity item, size_t index) {
  const auto& def = registry.get<ItemDef>(item);
  if (index >= PARTS || def.type != ItemType::ITEM_RIDING || def.part_index != index) return false;
  if (registry.get<Component::Item>(item).life == 0 && index != ENGINE) return false;
  const auto& data = *registry.ctx<std::shared_ptr<const GameData>>();
  const auto job = registry.get<Component::BasicInfo>(who).job;
  if (def.required_class != 0 && !data.class_includes(def.required_class, job)) return false;
  // Only what is an ability is checked.
  return std::all_of(def.requirements.begin(), def.requirements.end(), [&](const auto& need) {
    const auto has = Battle::ability(registry, who, need.type);
    return !has || *has >= need.value;
  });
}

int32_t cart_max_hp(const Registry& registry, Entity entity) {
  int32_t hp = 0;
  for (size_t index = 0; index < PARTS; ++index) {
    if (const auto mounted = part(registry, entity, index); mounted != entt::null) {
      hp += registry.get<ItemDef>(mounted).cart_hp;
    }
  }
  return hp;
}

bool can_ride(const Registry& registry, Entity entity) {
  return part(registry, entity, BODY) != entt::null && part(registry, entity, ENGINE) != entt::null &&
         part(registry, entity, LEGS) != entt::null;
}

bool refused(uint16_t body_subtype, uint8_t refused) { return ((body_subtype % 3) & refused) != 0; }

bool out_of_fuel(const Registry& registry, Entity entity) {
  if (!riding(registry, entity)) return false;
  const auto engine = part(registry, entity, ENGINE);
  return engine == entt::null || registry.get<Component::Item>(engine).life == 0;
}

bool can_fight(const Registry& registry, Entity entity) {
  const auto arms = part(registry, entity, ARMS);
  return arms != entt::null && registry.get<ItemDef>(arms).range > 0 && !out_of_fuel(registry, entity) &&
         Battle::weight_rate(registry, entity) < Battle::no_fight_rate;
}

Fuel use_fuel(uint16_t& life, uint16_t fuel_use) {
  if (life > fuel_use) {
    const auto before = life / 10;
    life -= fuel_use;
    return {life / 10 != before, false};
  }
  life = 0;
  return {true, true};
}
}  // namespace Riding
