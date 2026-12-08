#pragma once

#include <cstdint>

namespace Component {
// A player's summon (CObjSUMMON): the skill that called it in, and how much
// of its owner's limit it takes (the NPC row's NeedSummonCount). Its owner
// is its Caller.
struct Summoned {
  uint16_t skill = 0;
  uint16_t need = 0;
};

// How much of a player's summon limit its summons take (m_iSummonMobCNT).
// Not saved.
struct Summons {
  uint16_t count = 0;
};
}  // namespace Component
