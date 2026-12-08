#pragma once

#include <chrono>

namespace Component {
// How far a player's reported stops may still move it (cm): spent by each
// stop believed and by walking, back at its move speed, at most
// Systems::stop_tolerance.
struct StopAllowance {
  float left;
  std::chrono::steady_clock::time_point at;
};
}  // namespace Component
