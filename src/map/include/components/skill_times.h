#pragma once

#include <chrono>
#include <cstdint>
#include <map>
#include <optional>

namespace Component {
// When a player last cast a skill, and from each slot and each cooldown
// group.
struct SkillTimes {
  using Time = std::chrono::steady_clock::time_point;
  std::optional<Time> last;
  std::map<uint16_t, Time> slots;
  std::map<uint16_t, Time> groups;
};
}  // namespace Component
