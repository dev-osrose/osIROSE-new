#pragma once

#include "entity.h"
#include "game_data.h"

#include "cli_skill_cast_self.h"

#include <chrono>
#include <cstdint>

class EntitySystem;

// Self skills (PAKCS_SKILL_CAST_SELF): checked, paid and shown; they land
// when their casting motion is over. What every skill cast checks.
namespace SkillCast {
// PAKCS_SKILL_CAST_SELF: the skill in that slot.
void cast_self(EntitySystem&, Entity, const RoseCommon::Packet::CliSkillCastSelf&);
// `entity` casts self skill `skill` from `slot`; whether it was taken.
// Refusals are logged, not told (the client checked the same).
bool cast_self_skill(EntitySystem&, Entity, uint16_t skill, uint16_t slot, std::chrono::steady_clock::time_point now);
// The skill in `slot` of `entity`'s skills; 0 for none.
uint16_t skill_in(const Registry&, Entity, size_t slot);
// Silenced, asleep or fainted: no skills.
bool held_by_state(const Registry&, Entity);
// Logs a refused skill; the client checked the same, so it is not told.
void log_refused(uint16_t skill, uint16_t slot, const char* why);
// Whether the weapon in hand and riding or not allow the skill.
bool may_use(const Registry&, Entity, const GameData::Skill&);
// Whether all the skill costs can be paid now.
bool can_pay(const Registry&, Entity, const GameData::Skill&);
// Pays what the skill costs, if all of it can be paid (MP cut by the
// MP-saving passive; HP has to leave 1).
bool pay(Registry&, Entity, const GameData::Skill&);
}  // namespace SkillCast
