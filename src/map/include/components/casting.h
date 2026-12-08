#pragma once

#include "entity.h"

#include <chrono>
#include <cstdint>
#include <optional>
#include <utility>

namespace Component {
// A skill on its way: a target or spot skill's caster walks into range;
// then the skill is cast (paid, started) until `ends_at`, when it lands. A
// self or spot skill's target is its caster.
struct Casting {
  Entity target = entt::null;
  uint16_t slot = 0;
  uint16_t skill = 0;
  // Whom it was attacking when it cast, to attack again after.
  std::optional<Entity> resume{};
  // Where it was walking to, to walk on after.
  std::optional<std::pair<float, float>> walk_to{};
  // Being cast, until then; none while walking into range.
  std::optional<std::chrono::steady_clock::time_point> ends_at{};
  // A spot skill's spot.
  std::optional<std::pair<float, float>> spot{};
  // A monster's casting motion (the NPC motion its script names).
  int8_t motion = 0;
};
}  // namespace Component
