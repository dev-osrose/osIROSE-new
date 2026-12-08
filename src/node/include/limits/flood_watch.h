#pragma once

#include <cstdint>

namespace Node {

// The seconds in which a connection was over its packet rate, of the last
// 64, each counted once it is over.
struct FloodWatch {
  int64_t second = -1;   // the second being counted
  bool held = false;     // a frame was refused in it
  uint64_t history = 0;  // bit n: held n + 1 seconds ago
};

// A frame was refused in second `now`.
void held(FloodWatch& watch, int64_t now);

// Whether `kick_after` of the last `window` seconds (at most 64) were held.
bool due(FloodWatch& watch, int64_t now, unsigned kick_after, unsigned window);

}  // namespace Node
