#pragma once

#include <cstdint>

// Founding a clan (CheckClanCreateCondition): the map takes the fee from a
// player of the level, the character server founds it or has it given back.
namespace ClanRules {
constexpr uint16_t found_level = 30;      // NEED_CLAN_CREATE_LEVEL
constexpr int64_t found_fee = 1'000'000;  // NEED_CLAN_CREATE_MONEY
}  // namespace ClanRules
