#pragma once

#include <chrono>

namespace Component {
// A GM's /mute: the character's chat goes nowhere until `until`. Kept in
// characters.muted_until, so it lasts across logins.
struct Muted {
  std::chrono::system_clock::time_point until;
};
}  // namespace Component
