#pragma once

#include <array>
#include <chrono>
#include <cstdint>
#include <optional>

namespace Component {
// What a potion of one kind (HP or MP) still has to give
// (CIngSTATUS::UpdateIngPOTION): all of `total` at a steady rate, over
// `length_ms`.
struct Potion {
  uint16_t status = 0;  // the state it came from (status_db.json)
  int32_t total = 0;
  int32_t given = 0;
  uint32_t elapsed_ms = 0;
  uint32_t length_ms = 1;
};

// The HP and MP potions a character has going.
struct Potions {
  std::optional<Potion> hp;
  std::optional<Potion> mp;
};

// When each kind of consumable cooldown (an item's DelayTimeType) last
// started (MAX_USEITEM_COOLTIME_TYPE kinds, 0 none).
struct ItemCooldowns {
  static constexpr size_t kinds = 4;
  std::array<std::optional<std::chrono::steady_clock::time_point>, kinds> started{};
};
}  // namespace Component
