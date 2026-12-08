#pragma once

#include "combat/damage.h"
#include "entity.h"
#include "game_data.h"

#include <cstdint>

class EntitySystem;

// Experience: what a kill gives (CCal::Get_EXP) and how it turns into levels
// (classUSER::Add_EXP in the original server, whose rules the client mirrors
// on a level up). At the original's rates: the world's exp and stamina rates
// are 100 %.
namespace Battle {

constexpr uint16_t max_level = 210;
constexpr uint16_t max_stamina = 5000;  // GetCur_MaxSTAMINA

// What experience changes on a character.
struct Progress {
  uint16_t level = 1;
  uint64_t xp = 0;
  uint64_t penalty_xp = 0;  // a death's debt, earned back before the next level
  uint16_t stamina = 0;
  uint32_t stat_points = 0;
  uint32_t skill_points = 0;
};

// Experience from `level` to the next, without the death penalty
// (CCal::Get_NeedRawEXP).
uint64_t need_raw_exp(uint16_t level);

// What `attacker_level` earns for having done `damage` to `monster`, whose
// NPC row gives `give_exp`. Never below 1.
uint64_t kill_exp(uint16_t attacker_level, const Fighter& monster, uint16_t give_exp, int64_t damage);

// The experience that takes `progress` to level `to` (its debt first);
// nothing when it is there already.
uint64_t exp_to_level(const Progress& progress, uint16_t to);

// Adds `exp` and the stamina it brings, and raises the level as far as it
// reaches: each level gives (short)(level × 0.8) + 10 stat points, and the
// skill points of skill_points.json. Returns the levels gained.
uint16_t gain_exp(Progress& progress, uint64_t exp, const GameData& data);

// Gives a living character `exp` and tells it (`source`: the object it came
// from). A level up fills HP and MP to the new limits and is shown to those
// in view.
void earn(EntitySystem& entitySystem, Entity entity, uint64_t exp, uint16_t source);

// A monster died: each player that hurt it and is still on its map earns
// its share by the damage it did.
void share_kill_exp(EntitySystem& entitySystem, Entity monster, uint16_t give_exp);

}  // namespace Battle
