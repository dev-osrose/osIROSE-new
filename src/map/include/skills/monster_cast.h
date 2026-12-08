#pragma once

#include "entity.h"

#include <chrono>
#include <cstdint>

// Monsters casting skills from their AI scripts (PerformSkill,
// CObjMOB::SetCMD_Skill2SELF/OBJ). A monster pays nothing and has no
// cooldowns; it plays the NPC motion the script names while it casts. The
// rest is a player's cast: Component::Casting, the landing, the effects.
namespace MonsterCast {
// `me` casts `skill` on `target`, playing `motion`; nothing while it is
// asleep, fainted, silenced or casting already.
void perform(Registry&, Entity me, Entity target, uint16_t skill, int8_t motion,
             std::chrono::steady_clock::time_point now);
}  // namespace MonsterCast
