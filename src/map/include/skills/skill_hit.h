#pragma once

#include "entity.h"
#include "game_data.h"

#include <chrono>
#include <cstdint>

class EntitySystem;

// What a skill does to whom it reaches: its states and instant changes, and
// a damage skill's hit.
namespace SkillHit {
using Clock = std::chrono::steady_clock;

// Skill kinds that hit (skill_table column 5).
constexpr uint16_t weapon_skill = 3;  // damage shown as PAKWC_SKILL_DAMAGE, then states
constexpr uint16_t magic_bolt = 6;    // damage shown as an attack's, then states

// The caster's INT as the effect packets carry it: a player's own, a
// monster's level.
uint16_t shown_int(const Registry&, Entity caster);
// `caster`'s skill `skill` on `target`, rolled: PAKWC_SKILL_EFFECT to those
// in view of the target when something landed, or `always`. A harmful
// skill makes a monster notice the caster; a state that lands may stop the
// target or turn a monster on the caster. The landed bits.
uint8_t effect_on(Registry&, Entity caster, Entity target, uint16_t skill, const GameData::Skill&, bool always,
                  Clock::time_point now);
// The same without packets: the landed bits.
uint8_t take_effect(Registry&, Entity caster, Entity target, uint16_t skill, const GameData::Skill&,
                    Clock::time_point now);
// An area skill's hit on `target` (Skill_DamageToAROUND): PAKWC_SKILL_DAMAGE
// with the immediate bit and the states that landed, to those in view of
// it; a miss with no state sends nothing.
void area_hit(EntitySystem&, Entity caster, Entity target, uint16_t skill, const GameData::Skill&,
              Clock::time_point now);
// A skill that reached `target` (not its caster) lands: a damage skill hits,
// anything else takes effect, on all within its scope of the target if it
// has one; a player whose states changed has its limits worked out again.
void target_effect(EntitySystem&, Entity caster, Entity target, uint16_t skill, const GameData::Skill&,
                   Clock::time_point now);
}  // namespace SkillHit
