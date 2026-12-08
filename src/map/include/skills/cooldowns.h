#pragma once

#include "entity.h"
#include "game_data.h"

#include <chrono>
#include <cstdint>

// Skill cooldowns (SKILL_DELAY_TIME, columns 20 and 27): 500 ms between
// any two skills, each slot its skill's cooldown, a group shared.
namespace Cooldowns {
using Clock = std::chrono::steady_clock;

// The slot a scroll casts from, for its cooldowns.
constexpr uint16_t scroll_slot = 0xFFFF;

// Whether `entity` may cast `row` from `slot` at `now`.
bool ready(const Registry&, Entity, uint16_t slot, const GameData::Skill&, Clock::time_point now);
// It cast `row` from `slot` at `now`.
void stamp(Registry&, Entity, uint16_t slot, const GameData::Skill&, Clock::time_point now);
}  // namespace Cooldowns
