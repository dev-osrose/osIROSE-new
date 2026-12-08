#pragma once

#include <chrono>
#include <cstdint>
#include <map>

namespace Component {
// A state on a player or a monster (a buff, a debuff, a control state).
struct State {
  uint16_t status = 0;  // its status_db row
  uint16_t skill = 0;   // the skill that put it there
  int32_t value = 0;
  std::chrono::steady_clock::time_point ends_at;
};

// The states on a player or a monster, one per kind (status_db Type).
struct States {
  std::map<uint16_t, State> by_kind;
};
}  // namespace Component
