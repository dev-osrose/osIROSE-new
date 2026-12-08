#pragma once

#include "entity.h"

#include <chrono>
#include <cstdint>
#include <optional>

struct GameData;

// The world clock: ticks of 10 s since a fixed epoch, from the wall clock,
// so every map server agrees and a restart keeps the time; a map's time of
// day and whether it is day there, as the client works them out.
namespace WorldClock {
inline constexpr int64_t tick_ms = 10'000;
// Ticks in a month: the world time quest conditions see, modulo this.
inline constexpr uint32_t month = 8640;
// 2026-11-16 00:00 UTC, in Unix milliseconds.
inline constexpr int64_t epoch_ms = 1'794'787'200'000;

// On the registry, the world tick in place of the wall clock's (tests).
struct Fixed {
  uint32_t tick = 0;
};

// World ticks since the epoch at `now`; 0 before it.
uint32_t tick(std::chrono::system_clock::time_point now);
// The world tick now: Fixed's if the registry has one.
uint32_t now(const Registry&);

// A map's time of day in ticks (the time of the month modulo its day cycle);
// none without a cycle.
std::optional<uint32_t> zone_time(const GameData&, uint16_t map, uint32_t tick);
// Whether it is day on a map (Is_DAY: from half the day's start to halfway
// between evening and night, inclusive); day without a cycle.
bool is_day(const GameData&, uint16_t map, uint32_t tick);
}  // namespace WorldClock
