#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace Component {
  // The character's clan (none: id 0). The character server owns it: it
  // tells the map (ISC_CLAN) and writes the database.
  // A clan skill, until `expires` (seconds since 1970; 0 for good).
  struct GuildSkill {
    int16_t id = 0;
    uint32_t expires = 0;
  };

  struct Guild {
    uint32_t id = 0;
    int32_t contribution = 0;
    uint8_t rank = 0;
    // What others see of it, from the character server.
    uint16_t mark_back = 0;
    uint16_t mark_center = 0;
    uint8_t level = 0;
    std::string name;
    // What quests ask of it.
    int32_t score = 0;
    int64_t money = 0;
    int16_t members = 0;
    std::vector<GuildSkill> skills;
    // A founding fee taken, until the character server says how it went.
    int64_t founding_fee = 0;
  };
}
