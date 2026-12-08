#pragma once

#include "entity.h"
#include "game_data.h"
#include "skills/effects.h"

#include <cstdint>

// What a skill does to a player (Skill_ApplyIngSTATUS): instant HP and MP
// changes, and states, each landing by its roll (the good or the bad one, by
// the status row's Kind).
namespace SkillEffect {
// What the rolls of a skill on a target go by.
struct Roll {
  int32_t caster_level = 0;
  int32_t caster_int = 0;
  int32_t target_level = 0;
  int32_t target_res = 0;
  int32_t target_avoid = 0;
  int32_t dice = 0;  // 1 + rand(100)
};

// What a skill's change comes to (Get_SkillAdjustVALUE): ability × rate /
// 100 + value × (INT + 300) / 315, as a short.
int32_t adjusted(int64_t ability, int32_t rate, int32_t value, int32_t caster_int);
// The slots of `row` that put a state (the rest are instant changes).
uint8_t state_bits(const GameData::Skill& row);
// Skill `row` with id `skill` on the player `target`. Bit `i`: slot `i`
// took (its state or, with none, its instant HP or MP change).
uint8_t on_player(Registry&, Entity target, uint16_t skill, const GameData::Skill& row, const Roll&,
                  Effects::Clock::time_point now);
// The same on the monster `target`: its own stats, speeds as its client
// takes them, instant HP changes on its health (MP changes count, but it has
// none).
uint8_t on_monster(Registry&, Entity target, uint16_t skill, const GameData::Skill& row, const Roll&,
                   Effects::Clock::time_point now);
}  // namespace SkillEffect
