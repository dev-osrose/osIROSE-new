#include "combat/speed.h"

#include "combat/swing.h"
#include "combat/weight.h"
#include "components/basic_info.h"
#include "components/computed_values.h"
#include "components/inventory.h"
#include "dataconsts.h"
#include "gear.h"
#include "outbox.h"
#include "skills/effects.h"
#include "skills/passives.h"
#include "srv_speed_changed.h"

#include <algorithm>

using namespace RoseCommon;

namespace Battle {
namespace {
// Row 0 of the boots table: the speed of no boots. The converter's export
// leaves the row out.
constexpr float bare_feet_speed = 65.f;
constexpr float base_item_speed = 20.f;
constexpr float dex_base = 500.f;
constexpr float cart_without_drive = 200.f;  // no working legs and engine
constexpr float loaded_cart_speed = 300.f;

// The speed a worn item adds, none when it is worn out.
std::optional<float> item_speed(const Registry& registry, Entity entity, size_t slot) {
  const auto item = registry.get<Component::Inventory>(entity).items[slot];
  if (item == entt::null || !registry.valid(item)) return std::nullopt;
  const auto* state = registry.try_get<Component::Item>(item);
  const auto* def = registry.try_get<ItemDef>(item);
  if (!state || !def || state->life == 0) return std::nullopt;
  return static_cast<float>(def->move_speed);
}

uint16_t at_least_walking(float speed) {
  return static_cast<uint16_t>(std::max(speed, static_cast<float>(WALK_SPEED)));
}

// The riding branch of Cal_RunSPEED.
uint16_t cart_speed(const Registry& registry, Entity entity) {
  const auto legs = item_speed(registry, entity, RidingItem::LEGS);
  const auto engine = item_speed(registry, entity, RidingItem::ENGINE);
  float speed = legs && engine ? *legs * *engine / 10.f : cart_without_drive;
  const auto& inventory = registry.get<Component::Inventory>(entity);
  for (size_t slot = RidingItem::BODY; slot <= RidingItem::ARMS; ++slot) {
    const auto part = inventory.items[slot];
    if (part == entt::null || !registry.valid(part)) continue;
    if (const auto* def = registry.try_get<ItemDef>(part)) {
      for (const auto& bonus : def->bonuses) {
        if (bonus.type == At::SPEED) speed += static_cast<float>(bonus.value);
      }
    }
  }
  if (weight_rate(registry, entity) >= walk_rate) speed = std::min(speed, loaded_cart_speed);
  return at_least_walking(speed);
}
}  // namespace

uint16_t run_speed(const Registry& registry, Entity entity) {
  const float boots = item_speed(registry, entity, EquippedPosition::BOOTS).value_or(bare_feet_speed);
  const float backpack = item_speed(registry, entity, EquippedPosition::BACKPACK).value_or(0.f);
  const auto gear = gear_of(registry, entity);
  const float dex = base_of(registry, entity, gear).dex;
  const float speed =
      (boots + backpack + base_item_speed) * (dex + dex_base) / 100.f + static_cast<float>(gear.add(At::SPEED));
  return at_least_walking(speed + Passive::bonus_exact(registry, entity, Passive::At::MOVE_SPEED, speed));
}

uint16_t base_run_speed(const Registry& registry, Entity entity) {
  const bool riding = registry.get<Component::ComputedValues>(entity).moveMode == MoveMode::DRIVE;
  return riding ? cart_speed(registry, entity) : run_speed(registry, entity);
}

void show_speeds(Registry& registry, Entity entity) {
  registry.ctx<Outbox>().send(
      Outbox::To::Nearby, entity,
      Packet::SrvSpeedChanged::create(registry.get<Component::BasicInfo>(entity).id,
                                      static_cast<int16_t>(base_run_speed(registry, entity)),
                                      static_cast<int16_t>(passive_attack_speed(registry, entity)),
                                      weight_rate(registry, entity)));
}

uint16_t move_speed(const Registry& registry, Entity entity) {
  const auto mode = registry.get<Component::ComputedValues>(entity).moveMode;
  if (mode == MoveMode::DRIVE) return base_run_speed(registry, entity);  // a cart's speed has no states
  if (mode != MoveMode::RUN) return WALK_SPEED;
  const auto* states = registry.try_get<Component::States>(entity);
  const int32_t run = run_speed(registry, entity);
  if (!states) return static_cast<uint16_t>(run);
  return at_least_walking(static_cast<float>(
      Effects::adjust(*states, run, Effects::Kind::INC_MOVE_SPEED, Effects::Kind::DEC_MOVE_SPEED, 0)));
}

}  // namespace Battle
