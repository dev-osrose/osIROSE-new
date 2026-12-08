#pragma once

#include "combat/experience.h"
#include "entity.h"

#include <cstdint>

// What dying costs (Set_PenalEXP, which the client and the original server
// share; the client takes the same experience off by itself).
namespace Battle {

constexpr uint32_t death_penalty_percent = 3;  // a death in the field
constexpr uint16_t death_penalty_from = 10;    // the level it starts at

// From level 10, `percent` % of what the level needs. What the character
// does not have becomes a debt (`penalty_xp`) to earn back before the next
// level, at most half a level. Returns what it took.
uint64_t death_penalty(Progress& progress, uint32_t percent);

// `killer` killed the player `victim`: a monster's kill costs experience,
// another player's nothing. What it took is kept for a resurrection.
void player_killed(Registry& registry, Entity victim, Entity killer);

}  // namespace Battle
