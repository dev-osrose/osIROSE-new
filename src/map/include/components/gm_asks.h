#pragma once

#include <string>
#include <vector>

namespace Component {
// The characters a GM's command asked the other maps about (ISC_GM), not
// answered yet: only their answers move or tell the GM anything.
struct GmAsks {
  std::vector<std::string> names;
};
}  // namespace Component
