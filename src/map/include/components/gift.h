#pragma once

#include "entity.h"

#include <cstdint>

namespace Component {
// An item on its way to a player (a summon's GiveItemToOwner): an entity of
// its own until it is handed over.
struct Gift {
  Entity to = entt::null;
  uint8_t type = 0;
  uint16_t id = 0;
  uint32_t count = 0;
};
}  // namespace Component
