#pragma once

#include "components/battle_stats.h"
#include "entity.h"
#include "game_data.h"

#include <cstdint>

class EntitySystem;

// Players' summons (skill type 14, CObjSUMMON).
namespace Summon {
constexpr uint16_t kind = 14;
constexpr int32_t limit = 50;              // GetMax_SummonCNT, before the passive
constexpr float range = 150;               // how far from its caster it appears (RegenCharacter)
constexpr uint16_t life_time_status = 43;  // IDX_ING_STB_DEC_LIFE_TIME

// A summon's stats (CObjSUMMON::SetCallerOBJ, the branch the client takes):
// its NPC row's, grown with the skill's level and its owner's.
struct Grown {
  Component::BattleStats stats;
  int32_t max_hp = 0;
};
Grown grown(const Component::BattleStats& base, int32_t row_hp, int32_t skill_level, int32_t owner_level);

// Whether `owner` has room for skill `row`'s monster within its limit
// (Skill_ActionCondition); true for every other skill.
bool room_for(EntitySystem&, Entity owner, const GameData::Skill& row);
// `owner`'s summoning skill lands: its monster within 150 of it, on its
// side, owned by it, with its life time, shown to those in view.
void call(EntitySystem&, Entity owner, uint16_t skill, const GameData::Skill& row);
}  // namespace Summon
