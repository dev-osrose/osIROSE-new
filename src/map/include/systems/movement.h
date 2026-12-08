#pragma once

#include "entity.h"
#include "epackettype.h"

#include <chrono>

namespace Systems {

using Clock = std::chrono::steady_clock;

// How far from where the server has a player its client may say it stopped
// (cm): the distance covered during network delay, far too little to be of
// use for teleporting.
constexpr float stop_tolerance = 1000.f;

// Whether to take the client's word that `entity` stopped at (x, y): only
// within what its stop allowance has left (spent then), and never a
// non-finite place. One budget with walking: without it a chain of stops,
// each just within the tolerance of the last, would move it anywhere at once.
bool believe_stop(Registry& registry, Entity entity, float x, float y, Clock::time_point now);

// `entity` walked `distance` (cm): its stops have that much less.
void spent_moving(Registry& registry, Entity entity, float distance);

// Before `entity`'s packet of `type` is handled: false when it may not act
// that way now (the dead lie still until they ask to be revived). Moving or
// attacking stands a sitting player up. Casting, it does nothing else.
bool may_act(Registry& registry, Entity entity, RoseCommon::ePacketType type);

}  // namespace Systems
