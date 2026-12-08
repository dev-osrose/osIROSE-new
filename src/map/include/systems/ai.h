#pragma once

#include "ai_data.h"
#include "combat/damage.h"
#include "entity.h"

#include <chrono>

// Monsters run by their AI scripts (GameData::ai). Each event runs the
// script's pattern for it: the first rule whose conditions all hold does its
// actions. What a rule needs that this server does not have yet (skills,
// summons, NPC variables, the world clock) never holds or does nothing.
namespace Systems::Ai {
using Clock = std::chrono::steady_clock;
using ::Ai::Event;

// The script of `monster`, if it has one.
const ::Ai::Script* script(const Registry& registry, Entity monster);

// Gives `monster` (just shown at its home) a Brain for `script` when the data
// has that script, and runs its Created pattern.
void awaken(Registry& registry, Entity monster, uint16_t script, Clock::time_point now, const Battle::Roll& roll);

// Runs `monster`'s pattern for `event`, with `other` the other character of
// the event (or entt::null) and `damage` the damage of a hit. False when it
// has no script.
bool react(Registry& registry, Entity monster, Event event, Entity other, int32_t damage, Clock::time_point now,
           const Battle::Roll& roll);

// `monster` was hit by `attacker`: the Damaged pattern, unless it is running
// away, or fighting and the script's damage rate skips this hit.
void damaged(Registry& registry, Entity monster, Entity attacker, int32_t damage, Clock::time_point now,
             const Battle::Roll& roll);

// Every monster whose idle interval has passed runs its Stop pattern if it
// stands idle (not walking, not fighting).
void think(Registry& registry, Clock::time_point now, const Battle::Roll& roll);

// How far from home a monster without a script chases before it runs back
// (the common scripts use 25 to 45 m).
constexpr float leash = 3000.f;

// Each monster fighting a target out of its reach: its AttackMove pattern,
// then, if it still fights that one, a step after it (its clients follow by
// themselves). One without a script gives up and runs home past the leash.
// A target that can no longer be fought, or is an ally now, is dropped.
void chase(Registry& registry, Clock::time_point now, const Battle::Roll& roll);

}  // namespace Systems::Ai
