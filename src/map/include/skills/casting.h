#pragma once

#include "components/casting.h"
#include "entity.h"
#include "game_data.h"

#include <chrono>
#include <cstdint>

class EntitySystem;

// Skills being cast: a target skill's walk into range, then the casting
// motion's time before the skill lands with its results and
// PAKWC_SKILL_FINISH, and what the caster does after.
namespace Casting {
using Clock = std::chrono::steady_clock;

// SKILL_ACTION_MODE (skill_table column 29): after the skill...
constexpr uint16_t after_attack = 1;   // ...attack the target;
constexpr uint16_t after_restore = 2;  // ...go back to what it was doing.

// How long a player casts `skill` (its casting motion for the weapon's
// motion type, then its repeat as many times as it says, at the skill's
// casting speed); 0 without a motion.
uint32_t casting_ms(const GameData::Skill&, const GameData::Motions&, uint16_t motion_type, bool female);
// How long `entity` casts `skill`: a player its casting motion as above, a
// monster the NPC motion `motion` (none for 0 or less), at the skill's
// casting speed.
uint32_t casting_time(const Registry&, Entity, const GameData::Skill&, int8_t motion);
// Paid and being cast: nothing else is done until it lands
// (__BLOCK_WHEN_SKILL).
bool is_casting(const Registry&, Entity);
// A target skill asked for and not started yet: a walk, an attack or a stop
// calls it off.
bool is_pending(const Registry&, Entity);
// The skill is paid for and shown: it lands now, or once its casting motion
// is over.
void cast_for(EntitySystem&, Entity, Component::Casting, Clock::time_point now);
// Every cast goes on: a pending target skill walks into range, starts or is
// called off (PAKWC_SKILL_CANCEL); one whose time is up lands.
void update(EntitySystem&, Clock::time_point now);
}  // namespace Casting
