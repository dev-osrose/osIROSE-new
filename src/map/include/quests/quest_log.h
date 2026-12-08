#pragma once

#include "components/quests.h"

#include "srv_quest_data.h"

#include <sqlpp23/mysql/mysql.h>

#include <cstdint>
#include <optional>
#include <string>

namespace QuestData {
class Db;
}

// A character's quests and quest variables (Component::Quests): its slots,
// its switches, the client's copy and the `quest_data` table.
namespace QuestLog {
// Each quest with a time limit runs out no later than `world_time` plus it
// (a limit made shorter since it was saved).
void clamp_expiries(Component::Quests&, const QuestData::Db&, uint32_t world_time);
// Switch `n` of the 512 (Get_SWITCH); one past them is off.
bool switch_on(const Component::Quests&, uint16_t n);
void set_switch(Component::Quests&, uint16_t n, bool on);

// The slot quest `id` is in, if the character has it.
std::optional<uint8_t> slot_of(const Component::Quests&, uint16_t id);
// The first free slot.
std::optional<uint8_t> free_slot(const Component::Quests&);

// PAKWC_QUEST_DATA as the client reads it (its variables are signed, the
// packet carries their bits). The wishlist rides along; the caller adds it.
RoseCommon::Packet::SrvQuestData packet(const Component::Quests&);

// The JSON kept in the table; anything unreadable reads as no quests.
std::string to_json(const Component::Quests&);
Component::Quests from_json(const std::string&);

// The `quest_data` table: a row per character that has any.
Component::Quests load(sqlpp::mysql::connection&, uint32_t character);
void save(sqlpp::mysql::connection&, uint32_t character, const Component::Quests&);
}  // namespace QuestLog
