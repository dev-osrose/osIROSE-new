#pragma once

#include "entity.h"

#include <chrono>
#include <cstdint>

class EntitySystem;

// Monsters called in by others' scripts (Create_PET,
// CZoneTHREAD::RegenCharacter). The AI queues each as an entity of its own
// (Component::CallIn); this system places them when they are due.
namespace Systems::CallIn {
using Clock = std::chrono::steady_clock;

// One of NPC row `npc` to come at (x, y) on `map` at `due`, owned by `caller`
// (null: by nobody).
void queue(Registry&, uint16_t npc, uint16_t map, float x, float y, Entity caller, Clock::time_point due);
// The calls that are due come: a monster each (none for an NPC row that is
// not a monster's), on its caller's team, owned by it, shown to those near.
void arrive(EntitySystem&, Clock::time_point now);
}  // namespace Systems::CallIn
