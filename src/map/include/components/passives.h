#pragma once

#include <cstdint>
#include <map>
#include <utility>

namespace Component {
// What a character's passive skills add, per ability (AT_*): a flat value
// and a rate in percent.
struct Passives {
  std::map<uint16_t, std::pair<int32_t, int32_t>> values;
  bool operator==(const Passives&) const = default;
};
}  // namespace Component
