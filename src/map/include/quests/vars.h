#pragma once

#include "components/quests.h"

#include <cstdint>
#include <optional>

// Quest variables and the operators that compare them (Check_QuestOP,
// Get_QuestVAR).
namespace QuestVars {
// `actual OP wanted`: 0 ==, 1 >, 2 >=, 3 <, 4 <=, 10 !=; any other never
// holds.
bool compare(uint8_t op, int64_t actual, int64_t wanted);

// `current` changed by operator `op`: 5 set, 6 add, 7 subtract, 8 zero, 9
// one; any other leaves it (Set_QuestVAR).
int64_t apply(uint8_t op, int64_t current, int64_t value);

// Ticks left before a quest's time runs out (GetRemainTIME): 0 when it has
// run out or has no limit.
uint32_t time_left(uint32_t expires, uint32_t world_time);

// Variable `n` of kind `type` (its high byte: 0 the quest's variables, 1
// its switches, 2 its time left, 3 episode, 4 job, 5 planet, 6 union); none
// when it needs a selected quest and there is none. Out of range is 0.
std::optional<int64_t> get(const Component::Quests&, std::optional<uint8_t> slot, uint16_t type, uint16_t n,
                           uint32_t world_time);
// Sets it, as the game's 16-bit value (time left cannot be set); false when
// it needs a selected quest and there is none.
bool set(Component::Quests&, std::optional<uint8_t> slot, uint16_t type, uint16_t n, int64_t value);
}  // namespace QuestVars
