#pragma once

#include "quests/objects.h"

#include <cstdint>

namespace Component {
// An event object of the map (CObjEVENT): its map block, its id there, and
// the variables quests keep on it (0 its status, not saved, as in the
// original). The client has its model and script.
struct EventObject {
  int8_t block_x = 0;
  int8_t block_y = 0;
  uint16_t event_id = 0;
  QuestObjects::Vars vars{};
};

// On a townsperson a quest hid (reward 034): shown with a negative id.
struct NpcHidden {};
}  // namespace Component
