#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace Component {
// The party a player is in, as the character server last told its map
// (ISC_PARTY): who leads, the rule, the party's level and exp, and every
// member (the leader first) by character id and name, wherever they are.
struct Party {
  struct Member {
    uint32_t char_id = 0;
    std::string name;
  };
  uint32_t id = 0;
  uint32_t leader = 0;
  uint8_t rule = 0;
  uint8_t level = 1;
  uint32_t exp = 0;
  uint16_t average_level = 1;  // of all its members
  std::vector<Member> members;
};
}  // namespace Component
