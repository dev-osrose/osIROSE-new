#pragma once

#include "entity.h"

#include "json.hpp"

#include <cstdint>

class EntitySystem;

// What quests see of a player's clan (conditions 023 to 030), as the
// character server last told its map, and do with it (rewards 023 to 028):
// changes are asked of the character server (ISC_CLAN_ADJUST), which saves
// them and tells every member; the clan's warp is this map's.
namespace QuestClan {
// Conditions 023 to 030; out of a clan only 023's "in none" holds.
bool condition(const Registry&, Entity, uint32_t kind, const nlohmann::json& fields);
// Rewards 023 to 028; false out of a clan (and 024 but for its master).
bool reward(EntitySystem&, Entity, uint32_t kind, const nlohmann::json& fields);
// The clan's score changed by `delta` (or set, `set`), by ability 92.
void score(EntitySystem&, Entity, int64_t value, bool set);
}  // namespace QuestClan
