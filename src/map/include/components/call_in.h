#pragma once

#include "entity.h"

#include <chrono>
#include <cstdint>

namespace Component {
// A monster on its way, called in by another's script: an entity of its own
// until it comes.
struct CallIn {
  uint16_t npc = 0;
  uint16_t map = 0;
  float x = 0, y = 0;
  Entity caller = entt::null;  // its owner, if called with "master"
  std::chrono::steady_clock::time_point due;
  int32_t team = 0;  // without a caller: its team (a quest's); 0 the monsters'
};
}  // namespace Component
