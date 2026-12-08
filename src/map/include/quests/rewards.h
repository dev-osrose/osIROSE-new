#pragma once

#include "quests/conditions.h"

#include <string>

// A quest trigger's rewards as quest_db.json has them, by their number.
namespace QuestData {
namespace Reward {
struct Quest {  // 000: add, remove, change or select a quest
  int32_t quest = 0;
  uint8_t op = 0;
};
struct Item {  // 001
  int32_t item = 0;
  uint8_t op = 0;
  int32_t count = 0;
  bool party = false;
};
struct QuestVariables {  // 002
  std::vector<Variable> variables;
};
struct Abilities {  // 003
  std::vector<Ability> abilities;
};
struct Variables {  // 004
  std::vector<Variable> variables;
};
struct Calculated {  // 005: experience, money or an item by an equation
  uint8_t target = 0;
  uint8_t equation = 0;
  int32_t value = 0;
  int32_t item = 0;
  bool party = false;
  int32_t item_option = 0;
};
struct Restore {  // 006
  int32_t hp_percent = 0;
  int32_t mp_percent = 0;
  bool party = false;
};
struct Teleport {  // 007
  uint16_t map = 0;
  int32_t x = 0;
  int32_t y = 0;
  bool party = false;
};
struct Spawn {  // 008
  uint16_t monster = 0;
  int32_t count = 0;
  uint8_t who = 0;
  uint16_t map = 0;
  int32_t x = 0;
  int32_t y = 0;
  int32_t range = 0;
  int32_t team = 0;
};
struct NextTrigger {  // 009
  std::string name;
};
struct ResetStats {};  // 010
struct ObjectVariable {  // 011
  uint8_t who = 0;
  uint16_t variable = 0;
  int32_t value = 0;
  uint8_t op = 0;
};
struct Message {  // 012
  uint8_t kind = 0;
  int32_t string = 0;
};
struct Delayed {  // 013
  uint8_t who = 0;
  uint32_t seconds = 0;
  std::string trigger;
};
struct Skill {  // 014
  uint16_t skill = 0;
  uint8_t op = 0;
};
struct Switch {  // 015
  uint16_t number = 0;
  uint8_t op = 0;
};
struct ZoneTrigger {  // 019
  uint16_t map = 0;
  int32_t team = 0;
  std::string trigger;
};
struct ShowNpc {  // 034
  uint8_t op = 0;
};
// Any other: its number and fields as written.
struct Other {
  uint32_t kind = 0;
  nlohmann::json fields;
};
}  // namespace Reward

using AnyReward =
    std::variant<Reward::Quest, Reward::Item, Reward::QuestVariables, Reward::Abilities, Reward::Variables,
                 Reward::Calculated, Reward::Restore, Reward::Teleport, Reward::Spawn, Reward::NextTrigger,
                 Reward::ResetStats, Reward::ObjectVariable, Reward::Message, Reward::Delayed, Reward::Skill,
                 Reward::Switch, Reward::ZoneTrigger, Reward::ShowNpc, Reward::Other>;

// One reward; throws nlohmann::json::exception on a field missing.
AnyReward reward_from_json(const nlohmann::json&);
}  // namespace QuestData
