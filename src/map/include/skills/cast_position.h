#pragma once

#include "entity.h"

#include "cli_skill_cast_position.h"

#include <chrono>
#include <cstdint>

class EntitySystem;

// Skills on a spot (PAKCS_SKILL_CAST_POSITION): checked as a target skill
// is and payable now, or refused unseen; shown; the caster walks into range
// of the spot, pays and casts (no PAKWC_SKILL_START), then the damage
// around it.
namespace SkillCast {
void cast_position(EntitySystem&, Entity, const RoseCommon::Packet::CliSkillCastPosition&);
// `entity` casts spot skill `skill` from `slot` on (x, y); whether it was
// taken.
bool cast_position_skill(EntitySystem&, Entity, uint16_t skill, uint16_t slot, float x, float y,
                         std::chrono::steady_clock::time_point now);
}  // namespace SkillCast
