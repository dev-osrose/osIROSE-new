#pragma once

#include <cstdint>
#include <functional>

namespace CharacterDb {

// Where a new character starts (cm).
struct Spot {
  float x, y;
  uint16_t map = 20;  // Birth Island (BEGINNER_ZONE)
};

// Where a new character revives until it saves a revive point: Adventure
// Plains (ADVENTURE_ZONE, map 22) at its start revive place, the revive
// point nearest the zone's start (Get_StartRevivePOS; JG01.lua's spawns).
inline constexpr Spot first_revive{575208, 510801, 22};

// The create screen's Start Point `choice` (CliCreateCharReq::zone): one of
// the original's five beginner spots on Birth Island (s_BeginnerPOS), or
// `random(5)`'s (0 to 4) for a choice out of range.
Spot beginner_spot(uint16_t choice, const std::function<uint32_t(uint32_t)>& random);

}  // namespace CharacterDb
