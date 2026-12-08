#pragma once

#include "entity.h"
#include "game_data.h"

#include <chrono>
#include <cstdint>
#include <vector>

class EntitySystem;

// Skills that reach everyone around a point (Skill_DamageToAROUND): around
// the caster (type 17) or a spot (type 7); and states and heals with a
// scope.
namespace Area {
using Clock = std::chrono::steady_clock;

// Skill kinds (skill_table column 5).
constexpr uint16_t spot = 7;          // damage around a spot (PAKCS_SKILL_CAST_POSITION)
constexpr uint16_t around_self = 17;  // damage around the caster, cast as a self skill

// The living on `caster`'s map within the skill's scope of (x, y) who pass
// its filter, the caster too; by object id.
std::vector<Entity> in_scope(const Registry&, Entity caster, float x, float y, const GameData::Skill&);
// One hit on each of them still alive when its turn comes.
void damage_around(EntitySystem&, Entity caster, float x, float y, uint16_t skill, const GameData::Skill&,
                   Clock::time_point now);
// A skill with a scope on states and heals (Skill_ChangeIngSTATUS,
// Skill_START_10_11): each one in scope of (x, y) gets it, its own
// PAKWC_SKILL_EFFECT when something landed; others' limits are worked out
// again at once. Whether the caster's are to be, after its FINISH.
bool effect_around(Registry&, Entity caster, float x, float y, uint16_t skill, const GameData::Skill&,
                   Clock::time_point now);
}  // namespace Area
