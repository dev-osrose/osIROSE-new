#include "quests/rewards.h"

#include "quests/fields.h"

namespace QuestData {
using namespace Fields;

AnyReward reward_from_json(const nlohmann::json& v) {
  using namespace Reward;
  const auto kind = number<uint32_t>(v, "Type");
  switch (kind) {
    case 0:
      return Quest{number<int32_t>(v, "Quest"), number<uint8_t>(v, "Op")};
    case 1:
      return Item{number<int32_t>(v, "Item"), number<uint8_t>(v, "Op"), number<int32_t>(v, "Count"),
                  flag(v, "PartyOption")};
    case 2:
      return QuestVariables{variables(v)};
    case 3:
      return Abilities{abilities(v)};
    case 4:
      return Variables{variables(v)};
    case 5:
      return Calculated{number<uint8_t>(v, "Target"), number<uint8_t>(v, "Equation"), number<int32_t>(v, "Value"),
                        number<int32_t>(v, "Item"),   flag(v, "PartyOption"),        number<int32_t>(v, "ItemOption")};
    case 6:
      return Restore{number<int32_t>(v, "HpPercent"), number<int32_t>(v, "MpPercent"), flag(v, "PartyOption")};
    case 7:
      return Teleport{number<uint16_t>(v, "Zone"), number<int32_t>(v, "X"), number<int32_t>(v, "Y"),
                      flag(v, "PartyOption")};
    case 8:
      return Spawn{number<uint16_t>(v, "Monster"), number<int32_t>(v, "Count"), number<uint8_t>(v, "Who"),
                   number<uint16_t>(v, "Zone"),    number<int32_t>(v, "X"),     number<int32_t>(v, "Y"),
                   number<int32_t>(v, "Range"),    number<int32_t>(v, "Team")};
    case 9:
      return NextTrigger{name(v, "NextTrigger")};
    case 10:
      return ResetStats{};
    case 11:
      return ObjectVariable{number<uint8_t>(v, "Who"), number<uint16_t>(v, "Variable"), number<int32_t>(v, "Value"),
                            number<uint8_t>(v, "Op")};
    case 12:
      return Message{number<uint8_t>(v, "MessageType"), number<int32_t>(v, "String")};
    case 13:
      return Delayed{number<uint8_t>(v, "Who"), number<uint32_t>(v, "Seconds"), name(v, "Trigger")};
    case 14:
      return Skill{number<uint16_t>(v, "Skill"), number<uint8_t>(v, "Op")};
    case 15:
      return Switch{number<uint16_t>(v, "Switch"), number<uint8_t>(v, "Op")};
    case 19:
      return ZoneTrigger{number<uint16_t>(v, "Zone"), number<int32_t>(v, "Team"), name(v, "Trigger")};
    case 34:
      return ShowNpc{number<uint8_t>(v, "Hide")};
    default:
      return Other{kind, v};
  }
}
}  // namespace QuestData
