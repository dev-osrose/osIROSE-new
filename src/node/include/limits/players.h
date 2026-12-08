#pragma once

#include "limits/bucket.h"

#include <cstdint>
#include <mutex>
#include <unordered_map>

namespace Node {

// The players in the game through this node: a place for each login
// session, held while it has a connection and for a grace after its last
// one closes (the client closes one link before it opens the next, and a
// dropped player may come back).
struct Players {
  struct Place {
    int connections = 0;
    Clock::time_point left;
  };
  std::mutex mutex;
  std::unordered_map<uint32_t, Place> places;
};

// Whether a new player fits under `max` (0: no cap).
bool room(Players& players, size_t max, Clock::time_point now, Clock::duration grace);

// A connection of `session` opened or closed.
void hold(Players& players, uint32_t session);
void leave(Players& players, uint32_t session, Clock::time_point now);

}  // namespace Node
