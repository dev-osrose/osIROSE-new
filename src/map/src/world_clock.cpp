#include "world_clock.h"

#include "game_data.h"

#include <algorithm>

namespace WorldClock {
uint32_t tick(std::chrono::system_clock::time_point now) {
  const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count();
  return static_cast<uint32_t>(std::clamp<int64_t>((ms - epoch_ms) / tick_ms, 0, UINT32_MAX));
}

uint32_t now(const Registry& registry) {
  if (const auto* fixed = registry.try_ctx<Fixed>()) return fixed->tick;
  return tick(std::chrono::system_clock::now());
}

std::optional<uint32_t> zone_time(const GameData& data, uint16_t map, uint32_t tick) {
  const auto day = data.days.find(map);
  if (day == data.days.end() || day->second.cycle == 0) return std::nullopt;
  return tick % month % day->second.cycle;
}

bool is_day(const GameData& data, uint16_t map, uint32_t tick) {
  const auto now = zone_time(data, map, tick);
  if (!now) return true;
  const auto& day = data.days.at(map);
  return *now >= day.day / 2 && *now <= (day.evening + day.night) / 2;
}
}  // namespace WorldClock
