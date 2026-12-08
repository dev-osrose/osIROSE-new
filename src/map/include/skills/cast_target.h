#pragma once

#include "entity.h"

#include "cli_skill_cast_target.h"

#include <chrono>
#include <cstdint>

class EntitySystem;

// Skills on others (PAKCS_SKILL_CAST_TARGET): checked and shown; the caster
// walks into range, pays and starts, and the skill lands when its casting
// motion is over.
namespace SkillCast {
void cast_target(EntitySystem&, Entity, const RoseCommon::Packet::CliSkillCastTarget&);
// `entity` casts target skill `skill` from `slot` on the object `target_id`
// in its view; whether it was taken.
bool cast_target_skill(EntitySystem&, Entity, uint16_t target_id, uint16_t skill, uint16_t slot,
                       std::chrono::steady_clock::time_point now);
}  // namespace SkillCast
