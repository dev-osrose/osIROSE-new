#pragma once

#include "entity.h"

#include <cstdint>

namespace Systems {

// An emote or motion (PAKWC_SET_ANIMATION) to the players who see `entity`:
// only the motions of the client's emote list, and only the stop bit (which
// ends a walk or an attack first) in `value`.
void emote(Registry& registry, Entity entity, uint16_t motion, uint16_t value);

}  // namespace Systems
