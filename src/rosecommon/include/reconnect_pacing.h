#pragma once

#include <algorithm>
#include <chrono>
#include <optional>

namespace RoseCommon {

// The wait before an ISC link reconnects. A link refused right after it
// connects (a wrong ISC password, say) would otherwise reconnect at once, over
// and over; the wait doubles from 1 s to 30 s while links drop within a
// minute or reconnects fail, and is back to 1 s after a link that held longer.
class ReconnectPacing {
 public:
  using Clock = std::chrono::steady_clock;

  void connected(Clock::time_point now) { connected_at_ = now; }

  // How long to wait before reconnecting a link that dropped at `now`.
  std::chrono::seconds next(Clock::time_point now) {
    if (connected_at_ && now - *connected_at_ >= std::chrono::minutes{1}) wait_ = std::chrono::seconds{1};
    connected_at_.reset();
    const auto wait = wait_;
    wait_ = std::min(wait_ * 2, std::chrono::seconds{30});
    return wait;
  }

 private:
  std::optional<Clock::time_point> connected_at_;  // of the link up now, if any
  std::chrono::seconds wait_{1};
};

}  // namespace RoseCommon
