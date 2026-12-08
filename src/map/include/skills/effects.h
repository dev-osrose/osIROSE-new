#pragma once

#include "components/states.h"

#include <cstdint>
#include <functional>
#include <vector>

// States (`c_dwIngFLAG`, CIngSTATUS): what they are, how one gives way to
// another, when they end, and how they are shown.
namespace Effects {
using Clock = std::chrono::steady_clock;

// State kinds (status_db Type, ING_*).
namespace Kind {
constexpr uint16_t POISONED = 3;
constexpr uint16_t INC_MAX_HP = 4;
constexpr uint16_t INC_MAX_MP = 5;
constexpr uint16_t INC_MOVE_SPEED = 6;
constexpr uint16_t DEC_MOVE_SPEED = 7;
constexpr uint16_t INC_ATTACK_SPEED = 8;
constexpr uint16_t DEC_ATTACK_SPEED = 9;
constexpr uint16_t INC_ATTACK = 10;
constexpr uint16_t DEC_ATTACK = 11;
constexpr uint16_t INC_DEFENCE = 12;
constexpr uint16_t DEC_DEFENCE = 13;
constexpr uint16_t INC_RESISTANCE = 14;
constexpr uint16_t DEC_RESISTANCE = 15;
constexpr uint16_t INC_HIT = 16;
constexpr uint16_t DEC_HIT = 17;
constexpr uint16_t INC_CRITICAL = 18;
constexpr uint16_t DEC_CRITICAL = 19;
constexpr uint16_t INC_AVOID = 20;
constexpr uint16_t DEC_AVOID = 21;
constexpr uint16_t DUMB = 22;
constexpr uint16_t SLEEP = 23;
constexpr uint16_t FAINTING = 24;
constexpr uint16_t DISGUISE = 25;
constexpr uint16_t TRANSPARENT = 26;
constexpr uint16_t SHIELD_DAMAGE = 27;
constexpr uint16_t DUMMY_DAMAGE = 28;
constexpr uint16_t LAST_LASTING = 29;
constexpr uint16_t CLEAR_GOOD = 30;
constexpr uint16_t CLEAR_BAD = 31;
constexpr uint16_t CLEAR_ALL = 32;
constexpr uint16_t CLEAR_INVISIBLE = 33;
constexpr uint16_t TAUNT = 34;
constexpr uint16_t REVIVE = 35;

// Kinds that last their time: 1 to 29, taunt and revive.
bool lasts(uint16_t kind);
// Kinds that clear others at once: 30 to 33.
bool clears(uint16_t kind);
}  // namespace Kind

// The bit of state kind `kind` in a status flag word: kinds 1-3 at bits 0-2,
// 4-29 at bits 4-29, taunt 31, revive 30; none for the clearing kinds.
uint32_t flag(uint16_t kind);
// FLAG_ING_BAD: poison, the decreases, silence, sleep, faint.
uint32_t bad_flags();
// FLAG_ING_GOOD: the increases, shield, dummy damage, disguise, transparent.
uint32_t good_flags();

uint32_t flags(const Component::States&);
int32_t value(const Component::States&, uint16_t kind);
// Puts `state` on as kind `kind` (IsEnableApplay): one of that kind already
// going gives way only to one that may stack and is at least as strong.
// Whether it took.
bool apply(Component::States&, uint16_t kind, bool can_stack, const Component::State& state);
// Takes off what has run out by `now`; their kinds.
std::vector<uint16_t> expire(Component::States&, Clock::time_point now);
// The flags as others see them, and the values that go after the char
// packets (Add_ADJ_STATUS): max HP up, move speed up and down, attack speed
// up and down, those set, in that order.
std::pair<uint32_t, std::vector<int16_t>> shown(const Component::States&);
// A clear (kinds 30-33): what it takes off ends at `now`. `profit` is a
// status row's Kind (0 good, 1 bad, 2 neither).
void clear(Component::States&, uint16_t clear, const std::function<int32_t(uint16_t)>& profit,
           Clock::time_point now);
// Getting on or off a cart (ClearAllGOOD): the good states go at once.
void clear_all_good(Component::States&);
// `x` with an increase and a decrease, at least `floor`.
int32_t adjust(const Component::States&, int32_t x, uint16_t inc, uint16_t dec, int32_t floor);

// Whether a bad state lands (Skill_ApplyIngSTATUS): ratio × (caster lv × 2 +
// caster INT + 20) / (target RES × 0.6 + 5 + target AVOID) over `roll`
// (1 + rand(100)).
bool bad_lands(int32_t ratio, int32_t caster_level, int32_t caster_int, int32_t res, int32_t avoid, int32_t roll);
// Whether a good state lands: ratio ≥ target lv − caster lv + roll.
bool good_lands(int32_t ratio, int32_t level_gap, int32_t roll);
}  // namespace Effects
