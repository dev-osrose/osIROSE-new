#pragma once

#include "json.hpp"

#include <cstdint>
#include <variant>
#include <vector>

// A quest trigger's conditions as quest_db.json has them (the game's .QSD
// files, CQuestDATA in the client's Common/IO_Quest.cpp), by their number.
namespace QuestData {
// A variable of a kind (`type`: quest, episode, job, planet, union...).
struct Variable {
  uint16_t variable = 0;
  uint16_t type = 0;
  int32_t value = 0;
  uint8_t op = 0;
};

struct Ability {
  uint16_t ability = 0;
  int32_t value = 0;
  uint8_t op = 0;
};

// An item (type * 1000 + id) held where (`place`: an equipment slot, or the
// quest's own items).
struct HeldItem {
  int32_t item = 0;
  uint16_t place = 0;
  int32_t count = 0;
  uint8_t op = 0;
};

struct NpcVariable {
  uint16_t npc = 0;
  uint16_t variable = 0;
};

namespace Condition {
struct Quest {  // 000: selects the quest, which it has to have
  int32_t quest = 0;
};
struct QuestVariables {  // 001
  std::vector<Variable> variables;
};
struct Variables {  // 002
  std::vector<Variable> variables;
};
struct Abilities {  // 003
  std::vector<Ability> abilities;
};
struct Items {  // 004
  std::vector<HeldItem> items;
};
struct Party {  // 005
  bool leader = false;
  int32_t level = 0;
};
struct Position {  // 006
  uint16_t map = 0;
  int32_t x = 0;
  int32_t y = 0;
  int32_t radius = 0;
};
struct WorldTime {  // 007
  uint32_t start = 0;
  uint32_t end = 0;
};
struct QuestTime {  // 008: the selected quest's time left
  uint32_t time = 0;
  uint8_t op = 0;
};
struct Skill {  // 009
  uint16_t low = 0;
  uint16_t high = 0;
  uint8_t op = 0;
};
struct Random {  // 010
  uint8_t low = 0;
  uint8_t high = 0;
};
struct ObjectVariable {  // 011: the selected NPC's (0) or event object's (1)
  uint8_t who = 0;
  uint16_t variable = 0;
  int32_t value = 0;
  uint8_t op = 0;
};
struct Event {  // 012: selects an event object
  uint16_t map = 0;
  int32_t x = 0;
  int32_t y = 0;
  int32_t event = 0;
};
struct SelectNpc {  // 013
  uint16_t npc = 0;
};
struct Switch {  // 014
  uint16_t number = 0;
  uint8_t op = 0;
};
struct PartyCount {  // 015
  uint16_t low = 0;
  uint16_t high = 0;
};
struct NpcVariables {  // 017
  NpcVariable first;
  NpcVariable second;
  uint8_t op = 0;
};
struct TimeOfDay {  // 018
  uint8_t day = 0;
  uint8_t from_hour = 0;
  uint8_t from_minute = 0;
  uint8_t to_hour = 0;
  uint8_t to_minute = 0;
};
// Any other: its number and fields as written.
struct Other {
  uint32_t kind = 0;
  nlohmann::json fields;
};
}  // namespace Condition

using AnyCondition =
    std::variant<Condition::Quest, Condition::QuestVariables, Condition::Variables, Condition::Abilities,
                 Condition::Items, Condition::Party, Condition::Position, Condition::WorldTime, Condition::QuestTime,
                 Condition::Skill, Condition::Random, Condition::ObjectVariable, Condition::Event,
                 Condition::SelectNpc, Condition::Switch, Condition::PartyCount, Condition::NpcVariables,
                 Condition::TimeOfDay, Condition::Other>;

// One condition; throws nlohmann::json::exception on a field missing.
AnyCondition condition_from_json(const nlohmann::json&);
// The variable and ability lists conditions and rewards share.
std::vector<Variable> variables(const nlohmann::json& from);
std::vector<Ability> abilities(const nlohmann::json& from);
}  // namespace QuestData
