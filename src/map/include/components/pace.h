#pragma once

#include <cstdint>

namespace Component {
// A monster's speeds (its NPC row), in cm/s: it walks when it wanders and
// runs when it chases or flees.
struct Pace {
  uint16_t walk = 0;
  uint16_t run = 0;
};
}  // namespace Component
