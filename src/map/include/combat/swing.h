#pragma once

#include "entity.h"
#include "game_data.h"

#include <cstdint>
#include <optional>

// When a fighter swings, and how far it reaches. A swing comes on the first
// update at or after its time, and the time of the one after counts from when
// this one was due, not from the update it came on: the original's frame loop
// carried a motion's left-over time into the next (CObjCHAR::Proc).
namespace Battle {

// The most a swing of a run comes before its motion has played out: a run
// that fell behind catches up by this much a swing at most (two 50 ms ticks).
constexpr int64_t catch_up = 100;

struct NextSwing {
  int64_t until = 0;    // it comes no sooner
  int64_t on_time = 0;  // its time on the run's own clock
  bool operator==(const NextSwing&) const = default;
};

// Time between two swings at `speed` (100 plays the motion at its own speed):
// the motion's length (Get_NeedTIME), or a second's stand-in without one.
int64_t swing_period(std::optional<GameData::Timing> motion, int32_t speed);

// The swing after one made at `now`. `run`: when this one was due on its
// run's clock, for a swing on a run; none for the first after a pause (a new
// target, a chase), whose run starts now. A late swing keeps the run's time,
// caught up by `catch_up` a swing at most; swings a stall missed are not
// made up.
NextSwing next_swing(std::optional<int64_t> run, int64_t now, int64_t period);

// A player's attack speed: 1500 / (the weapon's speed + 5) with what the gear
// adds, never below 30 (Get_nAttackSPEED).
int32_t attack_speed(const Registry& registry, Entity entity);
// What passive skills add to the attack speed (the client is told it).
int32_t passive_attack_speed(const Registry& registry, Entity entity);

// A player's reach in cm: the weapon's range, or the cart's arms', plus a
// body's width.
float attack_range(const Registry& registry, Entity entity);

// A reach of `range` from something `scale` percent its model's size: the
// game adds 120 cm per full size.
float scaled_range(uint16_t range, uint16_t scale);

// The attack motion: a player's by its weapon and body, a monster's by its
// NPC row.
std::optional<GameData::Timing> attack_motion(const Registry& registry, Entity entity);

}  // namespace Battle
