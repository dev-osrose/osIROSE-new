#pragma once

#include "components/battle_stats.h"
#include "entity.h"

#include <cstddef>
#include <cstdint>
#include <optional>

// The client's stat formulas (CUserDATA::Cal_* in Common/CUserDATA.cpp, the
// branches live in it). Not counted yet, as the server has no systems for
// them: passive skills and buffs.
namespace Battle {

// The ability numbers of item bonuses (AT_* in the client).
namespace At {
constexpr uint16_t STR = 10;
constexpr uint16_t DEX = 11;
constexpr uint16_t INT = 12;
constexpr uint16_t CON = 13;
constexpr uint16_t CHARM = 14;
constexpr uint16_t SENSE = 15;
constexpr uint16_t HP = 16;
constexpr uint16_t MP = 17;
constexpr uint16_t ATTACK = 18;
constexpr uint16_t DEFENCE = 19;
constexpr uint16_t HIT = 20;
constexpr uint16_t RESISTANCE = 21;
constexpr uint16_t AVOID = 22;
constexpr uint16_t SPEED = 23;
constexpr uint16_t ATTACK_SPEED = 24;
constexpr uint16_t WEIGHT = 25;
constexpr uint16_t CRITICAL = 26;
constexpr uint16_t LEVEL = 31;
constexpr uint16_t MAX_HP = 38;
constexpr uint16_t MAX_MP = 39;
constexpr uint16_t STAMINA = 76;
constexpr size_t COUNT = 128;
}  // namespace At

// A monster's row of the NPC table.
struct MonsterRow {
  int32_t level = 0;
  int32_t attack = 0;
  int32_t hit = 0;
  int32_t defence = 0;
  int32_t resistance = 0;
  int32_t avoid = 0;
  bool magic = false;
};

// A player's, from Stats, Level, BasicInfo (the job), Inventory and
// ComputedValues (riding); the refine grades and gems from GameData.
Component::BattleStats player(const Registry& registry, Entity entity);
Component::BattleStats monster(const MonsterRow& row);

// A player's ability `at` with what its gear adds (the stats, GetCur_*), or
// its level; nothing for the rest (Check_EquipCondition takes those as met).
std::optional<int32_t> ability(const Registry& registry, Entity entity, uint16_t at);

// The ammunition slot a right-hand weapon of `subtype` shoots from
// (GetShotTYPE): 132 arrows, 133 bullets, 134 throwing; 0 when it shoots
// nothing.
int shot_slot(uint16_t subtype);

// Cal_MaxHP and Cal_MaxMP.
int32_t max_hp(const Registry& registry, Entity entity);
int32_t max_mp(const Registry& registry, Entity entity);

// Works a player's numbers out again after its stats, level or gear changed:
// its BattleStats, and max HP and MP (HP and MP above them come down).
// Nothing for an entity that is not a loaded character.
void refresh(Registry& registry, Entity entity);

}  // namespace Battle
