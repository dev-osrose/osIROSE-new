#pragma once

#include "entity.h"

#include <cstdint>
#include <optional>

// Whose side things are on (the original's and the client's Is_ALLIED): a
// target on team -1 is always an enemy; otherwise two are allies when their
// teams are equal or the product of the two is at most 100. So players (2)
// are allies of each other and of NPCs (1), monsters (100) enemies of
// players and allies of each other.
namespace Teams {
constexpr int32_t npc = 1;
constexpr int32_t player = 2;  // TEAMNO_USER, again on every map join
constexpr int32_t monster = 100;
constexpr int32_t enemy = -1;  // everyone's enemy

// Is_ALLIED: whether `a` takes `b` for an ally.
constexpr bool allied(int32_t a, int32_t b) { return b != enemy && (a == b || int64_t{a} * b <= 100); }

// The team of a player or a monster (BasicInfo::teamId); NPCs and the rest
// have none.
std::optional<int32_t> team(const Registry& registry, Entity entity);

// Whether `a` takes `b` for an ally. Without PK on the map (or with an
// invincible GM among them), players are allies of players whatever their
// teams; without a team, nobody is an ally.
bool allied(const Registry& registry, Entity a, Entity b);
}  // namespace Teams
