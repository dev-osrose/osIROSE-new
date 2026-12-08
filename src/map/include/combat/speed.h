#pragma once

#include "entity.h"

#include <cstdint>

// How fast a player moves, as its client works it out (CUserDATA::Cal_RunSPEED):
// the server must move a walker at its client's speed, or the two disagree
// where it stops.
namespace Battle {

// On foot: (boots + backpack + 20) * (DEX + 500) / 100 + AT_SPEED, DEX and
// AT_SPEED with what the gear adds; never below the walking speed.
uint16_t run_speed(const Registry& registry, Entity entity);

// The running speed, or on a cart the cart's (legs × engine / 10 and its
// parts' bonuses, at most 300 when loaded): what clients are told.
uint16_t base_run_speed(const Registry& registry, Entity entity);

// By the move mode: the walking speed, or base_run_speed.
uint16_t move_speed(const Registry& registry, Entity entity);

// Tells those in view (and the player) its speeds (PAKWC_SPEED_CHANGED): the
// run speed, what passives add to the attack speed, and the weight rate.
void show_speeds(Registry& registry, Entity entity);

}  // namespace Battle
