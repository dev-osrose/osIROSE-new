#pragma once

#include <chrono>
#include <optional>

namespace Core {

// When a client refreshes its session (the `time` the LoginServer's
// stale-session sweep goes by: older than 5 minutes is dropped): a map client
// at its first PAKCS_ALIVE, a char client at its first tick after the join,
// then at most every 2 minutes. One per client.
class SessionRefresh {
 public:
  static constexpr std::chrono::minutes every{2};

  bool due(std::chrono::steady_clock::time_point now) {
    if (last_ && now - *last_ < every) return false;
    last_ = now;
    return true;
  }

 private:
  std::optional<std::chrono::steady_clock::time_point> last_;
};

}  // namespace Core
