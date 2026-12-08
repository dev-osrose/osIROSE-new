#include "combat/swing.h"

#include "components/character_graphics.h"
#include "components/computed_values.h"
#include "components/inventory.h"
#include "components/mob.h"
#include "dataconsts.h"
#include "gear.h"
#include "skills/effects.h"
#include "skills/passives.h"

#include <algorithm>
#include <memory>

using namespace RoseCommon;

namespace Battle {
namespace {
// How long an attack motion is taken to play at its own speed without data.
constexpr int64_t attack_motion_ms = 1000;
constexpr int64_t speed_scale = 100;
// Row 0 of the weapon table is bare hands; the converter's export leaves it out.
constexpr uint16_t bare_hands_speed = 8;
constexpr uint16_t bare_hands_range = 100;
constexpr uint16_t no_arms_range = 70;  // a cart without arms (AVT_ATTACK_RANGE)
constexpr uint16_t full_size = 100;
constexpr float body_width = 120.f;
constexpr int32_t min_attack_speed = 30;

const ItemDef* weapon_of(const Registry& registry, Entity entity) {
  const auto item = registry.get<Component::Inventory>(entity).items[EquippedPosition::WEAPON_R];
  if (item == entt::null || !registry.valid(item)) return nullptr;
  return registry.try_get<ItemDef>(item);
}
}  // namespace

int64_t swing_period(std::optional<GameData::Timing> motion, int32_t speed) {
  if (motion && motion->frame_count > 0 && motion->frames_per_second > 0) {
    const double rate = static_cast<double>(std::max(speed, 1)) / speed_scale * motion->frames_per_second;
    return static_cast<int64_t>(1000.0 * motion->frame_count / rate);
  }
  return attack_motion_ms * speed_scale / std::max<int64_t>(speed, 1);
}

NextSwing next_swing(std::optional<int64_t> run, int64_t now, int64_t period) {
  if (!run) return {now + period, now + period};
  const int64_t behind = std::max<int64_t>(now - *run, 0);
  const int64_t on_time = *run + (behind / period + 1) * period;
  return {std::max(on_time, now + period - catch_up), on_time};
}

namespace {
// Without passives: 1500 / (the weapon's speed + 5) with what the gear adds.
int32_t gear_attack_speed(const Registry& registry, Entity entity) {
  const auto* weapon = weapon_of(registry, entity);
  const float speed = weapon ? weapon->attack_speed : bare_hands_speed;
  const auto bonus = gear_of(registry, entity).add(At::ATTACK_SPEED);
  return static_cast<int16_t>(1500.f / (speed + 5.f) + static_cast<float>(bonus));
}
}  // namespace

int32_t attack_speed(const Registry& registry, Entity entity) {
  auto speed = gear_attack_speed(registry, entity) + passive_attack_speed(registry, entity);
  if (const auto* states = registry.try_get<Component::States>(entity)) {
    speed = Effects::adjust(*states, speed, Effects::Kind::INC_ATTACK_SPEED, Effects::Kind::DEC_ATTACK_SPEED, 0);
  }
  return std::max<int32_t>(speed, min_attack_speed);
}

int32_t passive_attack_speed(const Registry& registry, Entity entity) {
  const auto* weapon = weapon_of(registry, entity);
  const auto passive = weapon ? Passive::At::speed_for(weapon->subtype) : std::nullopt;
  return passive ? Passive::bonus(registry, entity, *passive, gear_attack_speed(registry, entity)) : 0;
}

float attack_range(const Registry& registry, Entity entity) {
  if (registry.get<Component::ComputedValues>(entity).moveMode == MoveMode::DRIVE) {
    const auto gear = gear_of(registry, entity);
    return scaled_range(gear.arms ? gear.arms.def->range : no_arms_range, full_size);
  }
  const auto* weapon = weapon_of(registry, entity);
  return scaled_range(weapon ? weapon->range : bare_hands_range, full_size);
}

float scaled_range(uint16_t range, uint16_t scale) {
  return static_cast<float>(range) + static_cast<float>(scale) / full_size * body_width;
}

std::optional<GameData::Timing> attack_motion(const Registry& registry, Entity entity) {
  const auto& motions = registry.ctx<std::shared_ptr<const GameData>>()->motions;
  if (const auto* mob = registry.try_get<Component::Mob>(entity)) return motions.npc_attack(mob->id);
  if (!registry.all_of<Component::Inventory>(entity)) return std::nullopt;
  const auto* weapon = weapon_of(registry, entity);
  const auto* looks = registry.try_get<Component::CharacterGraphics>(entity);
  // Odd races are female.
  const bool female = looks && looks->race % 2 == 1;
  return motions.avatar_attack(weapon ? weapon->motion_type : 0, female);
}

}  // namespace Battle
