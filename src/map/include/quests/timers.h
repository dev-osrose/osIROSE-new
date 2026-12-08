#pragma once

#include "entity.h"

#include <chrono>
#include <cstdint>
#include <vector>

class EntitySystem;

// Triggers quests leave for later: a
// townsperson's trigger some seconds on (reward 013; run with no player),
// and a trigger for every player of the map at the next tick (reward 019).
namespace QuestTimers {
using Clock = std::chrono::steady_clock;

// On a townsperson: the trigger it runs, and when (one at a time).
struct Later {
  Clock::time_point due;
  uint32_t hash = 0;
};

// In the registry's context: triggers every player of the map (of `team`;
// 0 any) runs at the next tick.
struct ZoneRuns {
  struct Run {
    int32_t team = 0;
    uint32_t hash = 0;
  };
  std::vector<Run> runs;
};

// The zone triggers queued, then the townspeople's that are due.
void run(EntitySystem&, Clock::time_point now);
}  // namespace QuestTimers
