#include "limits/flood_watch.h"

#include <bit>

namespace Node {
namespace {
// Closes the seconds before `now` into the history.
void roll(FloodWatch& watch, int64_t now) {
  if (watch.second < 0) {
    watch.second = now;
    return;
  }
  const int64_t passed = now - watch.second;
  if (passed <= 0) return;
  watch.history = passed >= 64 ? 0 : watch.history << passed;
  if (watch.held && passed <= 64) watch.history |= uint64_t{1} << (passed - 1);
  watch.held = false;
  watch.second = now;
}
}  // namespace

void held(FloodWatch& watch, int64_t now) {
  roll(watch, now);
  watch.held = true;
}

bool due(FloodWatch& watch, int64_t now, unsigned kick_after, unsigned window) {
  roll(watch, now);
  const uint64_t last = window >= 64 ? ~uint64_t{0} : (uint64_t{1} << window) - 1;
  return static_cast<unsigned>(std::popcount(watch.history & last)) >= kick_after;
}

}  // namespace Node
