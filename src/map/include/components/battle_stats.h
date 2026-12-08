#pragma once

#include <cstdint>

namespace Component {
// What a fighter fights with (the client's Cal_ATTACK, Cal_HIT and so on):
// a player's from its stats and gear (BattleStats::refresh), a monster's from
// its NPC row.
struct BattleStats {
  int32_t attack = 0;
  int32_t hit = 0;
  int32_t defence = 0;
  int32_t resistance = 0;
  int32_t avoid = 0;
  int32_t critical = 0;
  bool magic = false;  // hits with the magic formula
};
}  // namespace Component
