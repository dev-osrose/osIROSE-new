#include "quests/conditions.h"

#include "quests/fields.h"

namespace QuestData {
using namespace Fields;

namespace {
template <class T, class Read>
std::vector<T> many(const nlohmann::json& from, const char* key, Read read) {
  std::vector<T> out;
  for (const auto& entry : from.at(key)) out.push_back(read(entry));
  return out;
}

NpcVariable npc_variable(const nlohmann::json& v) {
  return {number<uint16_t>(v, "Npc"), number<uint16_t>(v, "Variable")};
}

Variable variable(const nlohmann::json& v) {
  return {number<uint16_t>(v, "Variable"), number<uint16_t>(v, "VariableType"), number<int32_t>(v, "Value"),
          number<uint8_t>(v, "Op")};
}
}  // namespace

std::vector<Variable> variables(const nlohmann::json& from) {
  return many<Variable>(from, "Variables", variable);
}

std::vector<Ability> abilities(const nlohmann::json& from) {
  return many<Ability>(from, "Abilities", [](const nlohmann::json& a) {
    return Ability{number<uint16_t>(a, "Ability"), number<int32_t>(a, "Value"), number<uint8_t>(a, "Op")};
  });
}

AnyCondition condition_from_json(const nlohmann::json& v) {
  using namespace Condition;
  const auto kind = number<uint32_t>(v, "Type");
  switch (kind) {
    case 0:
      return Quest{number<int32_t>(v, "Quest")};
    case 1:
      return QuestVariables{variables(v)};
    case 2:
      return Variables{variables(v)};
    case 3:
      return Abilities{abilities(v)};
    case 4:
      return Items{many<HeldItem>(v, "Items", [](const nlohmann::json& i) {
        return HeldItem{number<int32_t>(i, "Item"), number<uint16_t>(i, "Where"), number<int32_t>(i, "Count"),
                        number<uint8_t>(i, "Op")};
      })};
    case 5:
      return Party{flag(v, "IsLeader"), number<int32_t>(v, "Level")};
    case 6:
      return Position{number<uint16_t>(v, "Zone"), number<int32_t>(v, "X"), number<int32_t>(v, "Y"),
                      number<int32_t>(v, "Radius")};
    case 7:
      return WorldTime{number<uint32_t>(v, "Time"), number<uint32_t>(v, "EndTime")};
    case 8:
      return QuestTime{number<uint32_t>(v, "Time"), number<uint8_t>(v, "Op")};
    case 9:
      return Skill{number<uint16_t>(v, "Skill1"), number<uint16_t>(v, "Skill2"), number<uint8_t>(v, "Op")};
    case 10:
      return Random{number<uint8_t>(v, "LowPercent"), number<uint8_t>(v, "HighPercent")};
    case 11:
      return ObjectVariable{number<uint8_t>(v, "Who"), number<uint16_t>(v, "Variable"), number<int32_t>(v, "Value"),
                            number<uint8_t>(v, "Op")};
    case 12:
      return Event{number<uint16_t>(v, "Zone"), number<int32_t>(v, "X"), number<int32_t>(v, "Y"),
                   number<int32_t>(v, "Event")};
    case 13:
      return SelectNpc{number<uint16_t>(v, "Npc")};
    case 14:
      return Switch{number<uint16_t>(v, "Switch"), number<uint8_t>(v, "Op")};
    case 15:
      return PartyCount{number<uint16_t>(v, "Number1"), number<uint16_t>(v, "Number2")};
    case 17:
      return NpcVariables{npc_variable(v.at("Npc1")), npc_variable(v.at("Npc2")), number<uint8_t>(v, "Op")};
    case 18:
      return TimeOfDay{number<uint8_t>(v, "Day"), number<uint8_t>(v, "Hour1"), number<uint8_t>(v, "Minute1"),
                       number<uint8_t>(v, "Hour2"), number<uint8_t>(v, "Minute2")};
    default:
      return Other{kind, v};
  }
}
}  // namespace QuestData
