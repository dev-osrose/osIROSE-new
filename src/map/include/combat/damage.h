#pragma once

#include "components/battle_stats.h"
#include "entity.h"

#include <cstdint>
#include <functional>

// Damage of a basic attack: the client's CCal::Get_DAMAGE and what it calls,
// on the branches live in it (IsTAIWAN() is true there).
// Between players the level ratio is the original server's.
namespace Battle {

// One side of a fight.
struct Fighter {
  bool is_user = false;  // a player; some formulas differ for them
  int32_t level = 0;
  Component::BattleStats stats;
  int32_t max_hp = 0;
  int32_t intelligence = 0;  // a monster's are its level (CObjMOB::Get_INT)
  int32_t sense = 0;
  int32_t dummy = 0;  // dummy damage (ING_DUMMY_DAMAGE): the share, in percent, added to its damage
};

// The outcome of one swing: a damage of zero is a miss.
struct Strike {
  uint32_t damage = 0;
  uint32_t action = 0;  // DAMAGE_ACTION_* bits

  bool missed() const { return damage == 0; }
};

// The game's 1 + RANDOM(n): a number in 1..n.
using Roll = std::function<int32_t(int32_t n)>;
Roll dice();

// From Client (a player), Level, BattleStats and Life.
Fighter fighter(const Registry& registry, Entity entity);

Strike strike(const Fighter& attacker, const Fighter& defender, const Roll& roll);

// What `strike` does past the success rate: CCal::Get_BasicDAMAGE (weapons
// and fists) and Get_MagicDAMAGE, given `success`.
Strike basic_hit(const Fighter& attacker, const Fighter& defender, int32_t success, const Roll& roll);
Strike magic_hit(const Fighter& attacker, const Fighter& defender, int32_t success, const Roll& roll);

// The damage of a skill of `damage_type` (0 normal, 1 weapon, 2 magic, 3
// bare hands) and `power`: the client's CCal::Get_SkillDAMAGE, roll by roll
// in its order, without the server copy's element multiplier and floor.
Strike skill_strike(const Fighter& attacker, const Fighter& defender, uint16_t damage_type, int32_t power,
                    const Roll& roll);

}  // namespace Battle
