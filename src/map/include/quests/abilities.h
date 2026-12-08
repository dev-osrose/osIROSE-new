#pragma once

#include "entity.h"

#include <cstdint>

// A character's abilities as quests see them (GetCur_AbilityValue), by the
// game's ability numbers.
namespace QuestAbilities {
inline constexpr uint16_t sex = 2;
inline constexpr uint16_t job = 4;
inline constexpr uint16_t union_id = 5;
inline constexpr uint16_t face = 8;
inline constexpr uint16_t hair = 9;
inline constexpr uint16_t str = 10;
inline constexpr uint16_t dex = 11;
inline constexpr uint16_t intelligence = 12;
inline constexpr uint16_t con = 13;
inline constexpr uint16_t charm = 14;
inline constexpr uint16_t sense = 15;
inline constexpr uint16_t hp = 16;
inline constexpr uint16_t mp = 17;
inline constexpr uint16_t exp = 30;
inline constexpr uint16_t level = 31;
inline constexpr uint16_t stat_points = 32;
inline constexpr uint16_t pk_flag = 33;
inline constexpr uint16_t team = 34;
inline constexpr uint16_t skill_points = 37;
inline constexpr uint16_t money = 40;
inline constexpr uint16_t stamina = 76;
inline constexpr uint16_t first_union_points = 81;
inline constexpr uint16_t last_union_points = 90;
inline constexpr uint16_t clan_score = 92;
inline constexpr uint16_t clan_rank = 93;

// Whether `ability` is its clan's (none holds out of a clan).
bool of_clan(uint16_t ability);
// Its ability `ability`; 0 for one this server does not keep.
int64_t get(const Registry&, Entity, uint16_t ability);
// Sets ability `ability` within its limits (HP at least 1, points as the
// packets carry them...); false for one a quest cannot set (experience and
// levels go through experience).
bool set(Registry&, Entity, uint16_t ability, int64_t value);
// Whether `ability` feeds the HP and MP limits: the job and the six stats.
bool feeds_limits(uint16_t ability);
}  // namespace QuestAbilities
