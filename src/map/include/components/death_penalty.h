#pragma once

#include <cstdint>

namespace Component {
// The experience a player's last death took (m_iAppliedPenaltyEXP), for a
// resurrection to give some back. Not saved.
struct DeathPenalty {
  uint64_t taken = 0;
};
}  // namespace Component
