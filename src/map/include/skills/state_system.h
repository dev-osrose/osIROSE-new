#pragma once

#include "entity.h"
#include "skills/effects.h"

// States running out on the map.
namespace Effects {
// Ends the states that have run out by `now`, telling those in view
// (PAKWC_CLEAR_STATUS: the flags still on, and the HP or MP now for each of
// those two that ended); a player's limits are worked out again and its
// speeds told.
void expire_all(Registry&, Clock::time_point now);
// A player's limits worked out again after its states changed, and its
// speeds told.
void stats_changed(Registry&, Entity);
}  // namespace Effects
