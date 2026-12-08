#pragma once

#include <array>
#include <chrono>
#include <cstdint>

namespace Component {
// A monster run by its AI script (ai_db.json): what the script keeps between
// events.
struct Brain {
  uint16_t script = 0;              // its ai_db.json id (the NPC row's AI type)
  std::array<int32_t, 5> vars{};    // CObjMOB::m_iAiVAR, each 0 to 500
  bool fleeing = false;             // running away: hits do not turn it
  std::chrono::steady_clock::time_point next_stop{};  // its next Stop check
};

// Where a monster appeared; its scripts walk it back there.
struct Home {
  float x = 0;
  float y = 0;
};
}  // namespace Component
