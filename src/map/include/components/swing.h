#pragma once

#include <cstdint>

namespace Component {
// A fighter's swing clock, in ms from now (Combat::update counts them down):
// no swing before `until`; `on_time` is when the last one was due on its
// run's own clock. `ready`: it stood in reach of its target at the last
// update, so the next swing goes on the run.
struct Swing {
  int64_t until = 0;
  int64_t on_time = 0;
  bool ready = false;
};
}  // namespace Component
