#pragma once

#include "entity.h"

#include <cstdint>
#include <vector>

class EntitySystem;

// A kill's exp shared among a party (CParty::AddEXP).
namespace Party {

// Within this of the monster, a member shares (PARTY_EXP_SHARED_RANGE).
constexpr float share_range = 5000.f;
// The rule bit sharing exp by level, not equally (BIT_PARTY_RULE_EXP_PER_PLAYER).
constexpr uint8_t exp_by_level = 0x01;

// What each of the members at `levels` gets of `total`, in a party of
// `party_level` whose members average `average`, by its `rule`.
std::vector<uint64_t> exp_shares(uint64_t total, uint8_t party_level, uint8_t rule, int average,
                                 const std::vector<int>& levels);

// `total`, earned by the hitters of `hitter`'s party, shared among its
// members near `monster` when more than one is, the character server told
// of a kill its leader was near; false when it is not shared.
bool share_kill(EntitySystem& entitySystem, Entity hitter, Entity monster, uint64_t total);

}  // namespace Party
