#pragma once

#include "entity.h"

#include <chrono>
#include <vector>

namespace Component {
// Something lying on the ground (CObjITEM): who may take it until
// `free_at` (null: anyone), and when it goes.
struct FieldItem {
  Entity owner = entt::null;
  std::chrono::steady_clock::time_point free_at;
  std::chrono::steady_clock::time_point gone_at;
  uint32_t party = 0;  // the owner's party when it dropped: its members share the right
};

// The players that hit a monster: when each first and last did. The first
// that hit it recently earns its drop (Give_EXP).
struct Hitters {
  struct Hit {
    Entity player = entt::null;
    std::chrono::steady_clock::time_point first;
    std::chrono::steady_clock::time_point last;
  };
  std::vector<Hit> hits;
};
}  // namespace Component
