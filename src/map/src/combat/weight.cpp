#include "combat/weight.h"

#include "cli_set_weight_req.h"
#include "components/basic_info.h"
#include "components/computed_values.h"
#include "components/inventory.h"
#include "components/item.h"
#include "components/level.h"
#include "components/stats.h"
#include "entity_system.h"
#include "gear.h"
#include "skills/passives.h"
#include "outbox.h"
#include "srv_set_weight.h"

#include <algorithm>

using namespace RoseCommon;

namespace Battle {
namespace {
constexpr int32_t base_weight = 1100;
constexpr int32_t per_level = 5;
constexpr int32_t per_str = 6;
constexpr uint16_t carrying_backpack = 162;  // a backpack the weight passives count for
constexpr uint32_t max_rate = 250;  // the highest rate the client works out
}  // namespace

uint32_t weight(const Registry& registry, Entity entity) {
  uint32_t total = 0;
  for (const auto item : registry.get<Component::Inventory>(entity).items) {
    if (item == entt::null || !registry.valid(item)) continue;
    const auto* state = registry.try_get<Component::Item>(item);
    const auto* def = registry.try_get<ItemDef>(item);
    if (!state || !def) continue;
    total += def->weight * (def->is_stackable ? state->count : 1);
  }
  return total;
}

int32_t max_weight(const Registry& registry, Entity entity) {
  const auto gear = gear_of(registry, entity);
  // Its STR with what its gear adds (GetCur_STR), no passives.
  const auto str = ability(registry, entity, At::STR).value_or(0);
  const auto max =
      base_weight + registry.get<Component::Level>(entity).level * per_level + str * per_str + gear.add(At::WEIGHT);
  // A carrying backpack's passive.
  const auto pack = registry.get<Component::Inventory>(entity).items[RoseCommon::EquippedPosition::BACKPACK];
  const bool carrying = pack != entt::null && registry.get<Component::Item>(pack).life > 0 &&
                        registry.get<RoseCommon::ItemDef>(pack).subtype == carrying_backpack;
  return carrying ? max + Passive::bonus(registry, entity, Passive::At::WEIGHT, max) : max;
}

uint8_t weight_rate(const Registry& registry, Entity entity) {
  using namespace Component;
  if (!registry.all_of<Level, Stats, Inventory, ComputedValues>(entity)) return 0;
  const auto max = max_weight(registry, entity);
  if (max <= 0) return 0;
  return static_cast<uint8_t>(std::min<uint64_t>(uint64_t{weight(registry, entity)} * 100 / max, max_rate));
}

bool too_heavy_to_fight(const Registry& registry, Entity entity) {
  return weight_rate(registry, entity) >= no_fight_rate;
}

void walk_if_loaded(Registry& registry, Entity entity) {
  auto* values = registry.try_get<Component::ComputedValues>(entity);
  if (values && values->moveMode == MoveMode::RUN && weight_rate(registry, entity) >= walk_rate) {
    values->moveMode = MoveMode::WALK;
    values->runSpeed = WALK_SPEED;
  }
}

void weight_request(EntitySystem& entitySystem, Entity entity, const Packet::CliSetWeightReq&) {
  auto& registry = entitySystem.registry();
  walk_if_loaded(registry, entity);
  const auto rate = weight_rate(registry, entity);
  if (auto* values = registry.try_get<Component::ComputedValues>(entity)) values->weightRate = rate;
  const auto& info = registry.get<Component::BasicInfo>(entity);
  registry.ctx<Outbox>().send(Outbox::To::Nearby, entity, Packet::SrvSetWeight::create(info.id, rate));
}

}  // namespace Battle
