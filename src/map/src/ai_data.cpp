#include "ai_data.h"

#include <fstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace Ai {
namespace {
int32_t number(const nlohmann::json& entry, const char* key) {
  const auto it = entry.find(key);
  return it != entry.end() && it->is_number() ? static_cast<int32_t>(it->get<double>()) : 0;
}

bool flag(const nlohmann::json& entry, const char* key) {
  const auto it = entry.find(key);
  return it != entry.end() && it->is_boolean() && it->get<bool>();
}

std::string text(const nlohmann::json& entry, const char* key) {
  const auto it = entry.find(key);
  return it != entry.end() && it->is_string() ? it->get<std::string>() : std::string{};
}

// `entry[key]` as one of `names` (its index), or `fallback`.
template <typename T, size_t N>
T named(const nlohmann::json& entry, const char* key, const std::array<std::string_view, N>& names, T fallback) {
  const auto value = text(entry, key);
  for (size_t i = 0; i < N; ++i) {
    if (names[i] == value) return static_cast<T>(i);
  }
  return fallback;
}

constexpr std::array<std::string_view, event_count> events{"Created", "Stop",   "AttackMove",
                                                          "Damaged", "Kill",   "Dead"};
constexpr std::array<std::string_view, 6> abilities{"Level",           "Attack", "Defense",
                                                    "MagicResistance", "Health", "Charm"};
constexpr std::array<std::string_view, 6> comparisons{"Equal",    "MoreThan",          "MoreThanOrEqualTo",
                                                      "LessThan", "LessThanOrEqualTo", "DoesntEqual"};
constexpr std::array<std::string_view, 3> operations{"Set", "Add", "Minus"};
constexpr std::array<std::string_view, 3> magic_statuses{"Good", "Bad", "Either"};
constexpr std::array<std::string_view, 3> skill_targets{"SelectedCharacter", "TargetCharacter", "Self"};
constexpr std::array<std::string_view, 3> arounds{"Self", "Attacker", "Target"};
// SpawnMonster and SpawnMonsterWithMasterType: within 1.5 m of itself.
constexpr int32_t call_in_range = 150;
constexpr int32_t cm_per_meter = 100;
constexpr std::array<std::pair<std::string_view, Action::Type>, 5> moves{{
    {"MoveToRandomPosition", Action::Type::MoveToRandomPosition},
    {"MoveToRandomSpawnLocation", Action::Type::MoveToRandomSpawnLocation},
    {"MoveToRandomPositionOfSelectedCharacter", Action::Type::MoveToRandomPositionOfSelectedCharacter},
    {"MoveAwayFromTarget", Action::Type::MoveAwayFromTarget},
    {"RunAway", Action::Type::RunAway},
}};

Condition condition(const nlohmann::json& entry) {
  using T = Condition::Type;
  Condition c;
  c.more = flag(entry, "More");
  c.ability = named(entry, "Ability", abilities, Ability::Level);
  c.compare = named(entry, "Operator", comparisons, Compare::Equal);
  c.variable = static_cast<uint8_t>(number(entry, "Variable"));
  const auto type = text(entry, "Type");
  if (type == "CheckDamage") {
    c.type = flag(entry, "Given") ? T::Other : T::CheckDamage;  // damage given: never checked
    c.value = number(entry, "Damage");
  } else if (type == "SelectNearestCharacterByType" || type == "SelectNearestCharacterByCount") {
    c.type = type == "SelectNearestCharacterByType" ? T::SelectNearestCharacterByType : T::SelectNearestCharacterByCount;
    c.value = number(entry, "Distance");
    c.allied = flag(entry, "IsAllied");
    c.min_level_difference = number(entry, "MinimumLevelDifference");
    c.max_level_difference = number(entry, "MaxmimumLevelDifference");  // as the export spells it
    c.count = number(entry, "CharacterCount");
    c.compare = named(entry, "Operation", comparisons, Compare::Equal);
  } else if (type == "CheckMoveDistance" || type == "CheckTargetDistance") {
    c.type = type == "CheckMoveDistance" ? T::CheckMoveDistance : T::CheckTargetDistance;
    c.value = number(entry, "Distance");
  } else if (type == "CheckDistanceBetweenOwner") {
    c.type = T::CheckDistanceBetweenOwner;
    c.value = number(entry, "Distance");
  } else if (type == "CheckTargetAbility") {
    c.type = T::CheckTargetAbility;
    c.value = number(entry, "Difference");
  } else if (type == "CheckHealth") {
    c.type = T::CheckHealth;
    c.value = number(entry, "Health");
  } else if (type == "Random") {
    c.type = T::Random;
    c.value = number(entry, "Percent");
  } else if (type == "CheckSourceAbility") {
    c.type = T::CheckSourceAbility;
    c.value = number(entry, "Value");
    c.compare = named(entry, "Operation", comparisons, Compare::Equal);
  } else if (type == "CheckAbility" || type == "CheckVariable") {
    c.type = type == "CheckAbility" ? T::CheckAbility : T::CheckVariable;
    c.value = number(entry, "Value");
  } else if (type == "CheckDateAndTime") {
    c.type = T::CheckDateAndTime;
    c.date = number(entry, "Date");
    c.from_minute = number(entry, "MinimumHour") * 60 + number(entry, "MinimumMinute");
    c.to_minute = number(entry, "MaximumHour") * 60 + number(entry, "MaximumMinute");
  } else if (type == "TimeOfDay") {
    c.type = T::TimeOfDay;
    c.is_true = flag(entry, "IsNight");
  } else if (type == "CheckZoneTime") {
    c.type = T::CheckZoneTime;
    c.from_minute = number(entry, "MinimumTime");
    c.to_minute = number(entry, "MaximumTime");
  } else if (type == "CheckMagicStatus") {
    c.type = T::CheckMagicStatus;
    c.check_target = flag(entry, "CheckTarget");
    c.status = named(entry, "Status", magic_statuses, MagicStatus::Either);
    c.is_true = flag(entry, "IsTrue");
  } else if (type == "HasTarget") {
    c.type = T::HasTarget;
  } else if (type == "CompareAbility") {
    c.type = T::CompareAbility;
  } else if (type == "CheckOwner") {
    c.type = T::CheckOwner;
  } else if (type == "CheckOwnerTarget") {
    c.type = T::CheckOwnerTarget;
  }
  return c;
}

Action action(const nlohmann::json& entry) {
  using T = Action::Type;
  Action a;
  const auto type = text(entry, "Type");
  if (type == "HaltActions") {
    a.type = T::HaltActions;
  } else if (type == "SetAIVariable") {
    a.type = T::SetAIVariable;
    a.variable = static_cast<uint8_t>(number(entry, "Variable"));
    a.value = number(entry, "Value");
    a.operation = named(entry, "Operator", operations, Operation::Set);
  } else if (type == "PerformEmotion") {
    a.type = T::PerformEmotion;
    a.value = number(entry, "Emotion");
  } else if (type == "AttackNearestCharacter" || type == "AttackNearestCharacterDuplicate") {
    a.type = T::AttackNearestCharacter;
  } else if (type == "AttackSelectedCharacter") {
    a.type = T::AttackSelectedCharacter;
  } else if (type == "AttackTargetCharacter") {
    a.type = T::AttackTargetCharacter;
  } else if (type == "MoveToNearbyCharacterByAbility") {
    a.type = T::MoveToNearbyCharacterByAbility;
    a.value = number(entry, "Distance");
    a.ability = named(entry, "Ability", abilities, Ability::Level);
    a.more = flag(entry, "More");
  } else if (type == "AttackTargetUsingAlliedMonsters" || type == "AttackTargetUsingNumberOfMonsters") {
    a.type = type == "AttackTargetUsingAlliedMonsters" ? T::AttackTargetUsingAlliedMonsters
                                                       : T::AttackTargetUsingNumberOfMonsters;
    a.value = number(entry, "Distance");
    a.count = number(entry, "Count");
  } else if (type.starts_with("SpawnMonster")) {
    // CAI_FILE scales AIACT_20's distance from meters, not AIACT_37's.
    const bool at_position = type.starts_with("SpawnMonsterAtPosition");
    const bool with_master = type.ends_with("WithMasterType");
    a.type = at_position ? (with_master ? T::SpawnMonsterAtPositionWithMasterType : T::SpawnMonsterAtPosition)
                         : (with_master ? T::SpawnMonsterWithMasterType : T::SpawnMonster);
    a.value = number(entry, "Monster");
    a.more = flag(entry, "IsMaster");
    a.around = named(entry, "Position", arounds, Around::Self);
    a.distance = !at_position ? call_in_range
                 : with_master ? number(entry, "Distance")
                               : number(entry, "Distance") * cm_per_meter;
  } else if (type == "CommitSuicide") {
    a.type = T::CommitSuicide;
  } else if (type == "GiveItemToOwner") {
    a.type = T::GiveItemToOwner;
    a.value = number(entry, "Item");
    a.count = number(entry, "Count");
  } else if (type == "MoveNearOwner") {
    a.type = T::MoveNearOwner;
  } else if (type == "AttackOwnerIfNotAlly") {
    a.type = T::AttackOwnerIfNotAlly;
  } else if (type == "PerformSkill") {
    a.type = T::PerformSkill;
    a.skill = static_cast<uint16_t>(number(entry, "Skill"));
    a.skill_target = named(entry, "Target", skill_targets, SkillTarget::Self);
    a.motion = static_cast<int8_t>(number(entry, "Motion"));
  } else if (type == "SetPlayerKillFlag") {
    a.type = T::SetPlayerKillFlag;
    a.value = number(entry, "Map");
    a.more = flag(entry, "IsEnabled");
  }
  for (const auto& [name, move] : moves) {
    if (name != type) continue;
    a.type = move;
    a.value = number(entry, "Distance");
    a.running = move == T::RunAway || flag(entry, "IsRunning");
  }
  return a;
}

template <typename T, typename F>
std::vector<T> list(const nlohmann::json& entry, const char* key, F read) {
  std::vector<T> out;
  const auto it = entry.find(key);
  if (it == entry.end() || !it->is_array()) return out;
  for (const auto& item : *it) out.push_back(read(item));
  return out;
}
}  // namespace

bool holds(Compare compare, int64_t left, int64_t right) {
  switch (compare) {
    case Compare::Equal: return left == right;
    case Compare::MoreThan: return left > right;
    case Compare::MoreThanOrEqualTo: return left >= right;
    case Compare::LessThan: return left < right;
    case Compare::LessThanOrEqualTo: return left <= right;
    case Compare::DoesntEqual: return left != right;
  }
  return false;
}

Scripts scripts_from_json(const nlohmann::json& rows) {
  Scripts scripts;
  if (!rows.is_array()) return scripts;
  for (const auto& row : rows) {
    Script script;
    script.idle_interval = static_cast<uint32_t>(number(row, "IdleInterval"));
    script.damage_rate = static_cast<uint32_t>(number(row, "DamageRate"));
    const auto patterns = row.find("Patterns");
    if (patterns != row.end() && patterns->is_array()) {
      for (const auto& pattern : *patterns) {
        // Only the six events run; the rest (Pattern6...) never do.
        const auto event = named(pattern, "On", events, static_cast<Event>(event_count));
        if (event == static_cast<Event>(event_count)) continue;
        script.rules[static_cast<size_t>(event)] = list<Rule>(pattern, "Rules", [](const nlohmann::json& rule) {
          return Rule{list<Condition>(rule, "Conditions", condition), list<Action>(rule, "Actions", action)};
        });
      }
    }
    scripts[static_cast<uint16_t>(number(row, "Id"))] = std::move(script);
  }
  return scripts;
}

Scripts load_scripts(const std::filesystem::path& dir) {
  const auto path = dir / "ai_db.json";
  if (!std::filesystem::exists(path)) return {};
  std::ifstream file(path);
  const auto rows = nlohmann::json::parse(file, nullptr, false);
  if (rows.is_discarded()) throw std::runtime_error("not valid JSON: " + path.string());
  return scripts_from_json(rows);
}

}  // namespace Ai
