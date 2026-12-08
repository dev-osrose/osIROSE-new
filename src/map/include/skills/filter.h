#pragma once

#include "entity.h"

#include <cstdint>

// Whom a skill may be used on (CObjCHAR::Skill_IsPassFilter, skill_table
// column 7).
namespace SkillFilter {
// What matters about a target, as seen from the caster.
struct Target {
  bool is_caster = false;
  bool caster_in_party = false;  // the caster has a party...
  bool same_party = false;       // ...and the target is in it
  bool is_player = false;
  bool is_monster = false;
  bool allied = false;  // by the team rule
  bool alive = false;
};

constexpr uint16_t dead_user = 9;  // SKILL_TARGET_FILTER_DEAD_USER: resurrection

// Whether a skill with `filter` may reach `target`. Only the living pass,
// but for resurrection, which takes a dead player on one's side.
bool passes(uint16_t filter, const Target& target);
// The same for `caster`'s skill on `target` in the world; townspeople are
// never targets.
bool reaches(const Registry&, Entity caster, Entity target, uint16_t filter);
}  // namespace SkillFilter
