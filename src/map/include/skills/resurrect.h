#pragma once

#include "entity.h"
#include "game_data.h"

#include <cstdint>

// Raising a dead player where it lies (skill type 20,
// CObjAVT::Resurrection).
namespace Resurrect {
constexpr uint16_t kind = 20;
constexpr int32_t hp_percent = 30;          // of its max health
constexpr uint16_t penalty_back_from = 10;  // Cancel_PenalEXP: the level it starts at

// `caster`'s resurrection lands on the dead player `target`:
// PAKWC_SKILL_EFFECT to those in view, then it is up with 30 % of its
// health, stopped, its states gone (PAKWC_CLEAR_STATUS), and from level 10
// the skill's power % of what its last death took back (PAKWC_SET_EXP).
void raise(Registry&, Entity caster, Entity target, uint16_t skill, const GameData::Skill&);
}  // namespace Resurrect
