#pragma once

#include "entity_system.h"

namespace Trade {
// Both are done: the offers checked against what each still has and room
// for what it gets, then swapped at once, each told its money and the
// slots that changed, then DONE; or nothing moves and both are told CANCEL.
void exchange(EntitySystem&, Entity a, Entity b);
}  // namespace Trade
