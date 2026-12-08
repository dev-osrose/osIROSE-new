#pragma once

#include "dataconsts.h"

#include <array>
#include <cstdint>

namespace Component {
// On a player: the monster whose death trigger its client was just told to
// run (PAKWC_NPC_EVENT); taken by its next trigger.
struct EventNpc {
  uint16_t npc = 0;
};

// On a player while its map's join trigger runs: a team it gets is in the
// JOIN_ZONE reply, not shown again.
struct Joining {};

// One quest item (item type 13) a quest holds.
struct QuestItem {
  uint8_t type = 0;
  uint16_t id = 0;
  uint32_t count = 0;
};

// A quest the character has, in one of its slots; id 0 is a free slot.
struct Quest {
  uint16_t id = 0;
  // When its time runs out (world time); 0 for no limit.
  uint32_t expires = 0;
  std::array<int16_t, RoseCommon::MAX_QUEST_VARS> vars{};
  // The quest's own 32 switches.
  uint32_t switches = 0;
  std::array<QuestItem, RoseCommon::MAX_QUEST_ITEMS> items{};
};

// A character's quests and the variables quest triggers keep for it, the
// fields of PAKWC_QUEST_DATA. Kept with the character.
struct Quests {
  std::array<int16_t, RoseCommon::MAX_CONDITIONS_EPISODE> episodes{};
  std::array<int16_t, RoseCommon::MAX_CONDITIONS_JOB> jobs{};
  std::array<int16_t, RoseCommon::MAX_CONDITIONS_PLANET> planets{};
  std::array<int16_t, RoseCommon::MAX_CONDITIONS_UNION> unions{};
  // 512 switches, 32 to a word.
  std::array<uint32_t, RoseCommon::MAX_SWITCHES> switches{};
  std::array<Quest, RoseCommon::MAX_QUESTS> quests{};
};
}  // namespace Component
