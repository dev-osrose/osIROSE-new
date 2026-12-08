#pragma once

#include "json.hpp"

#include <array>
#include <cstdint>
#include <filesystem>
#include <map>
#include <vector>

// The monsters' AI scripts (ai_db.json, the game's .aip files): for each event
// a list of rules; the first whose conditions all hold runs its actions.
namespace Ai {

// When a pattern runs (the original's CObjMOB::Do_*AI).
enum class Event : uint8_t { Created, Stop, AttackMove, Damaged, Kill, Dead };
constexpr size_t event_count = 6;

// AI_Get_Ability's abilities.
enum class Ability : uint8_t { Level, Attack, Defense, MagicResistance, Health, Charm };

enum class Compare : uint8_t { Equal, MoreThan, MoreThanOrEqualTo, LessThan, LessThanOrEqualTo, DoesntEqual };
bool holds(Compare compare, int64_t left, int64_t right);

enum class Operation : uint8_t { Set, Add, Minus };

// CheckMagicStatus: which states count (FLAG_ING_GOOD, FLAG_ING_BAD, either).
enum class MagicStatus : uint8_t { Good, Bad, Either };
// PerformSkill: on whom (F_AIACT24): the character the conditions found,
// its attack target, itself.
enum class SkillTarget : uint8_t { Selected, Target, Self };
// SpawnMonster...: around whom the new one comes (itself, the one that hit
// it, what it attacks).
enum class Around : uint8_t { Self, Attacker, Target };

// One condition. Only the fields of its type are used; distances are in
// metres, as the scripts have them.
struct Condition {
  enum class Type : uint8_t {
    Other,  // one this server does not check yet: it never holds
    CheckDamage,
    SelectNearestCharacterByType,
    SelectNearestCharacterByCount,
    CheckMoveDistance,
    CheckTargetDistance,
    CheckTargetAbility,
    CheckHealth,
    Random,
    HasTarget,
    CompareAbility,
    CheckAbility,
    CheckSourceAbility,
    CheckVariable,
    CheckOwner,
    CheckOwnerTarget,
    CheckDistanceBetweenOwner,
    CheckDateAndTime,
    CheckMagicStatus,
    TimeOfDay,      // is_true: night
    CheckZoneTime,  // its map's time of day from `from_minute` to `to_minute` (in ticks)
  };
  Type type = Type::Other;
  int32_t value = 0;  // Damage, Distance, Percent, Health, Value or Difference
  bool more = false;
  Ability ability = Ability::Level;
  Compare compare = Compare::Equal;
  uint8_t variable = 0;
  // The scans (SelectNearestCharacterBy*): who counts, and how many.
  bool allied = false;
  int32_t min_level_difference = 0;
  int32_t max_level_difference = 0;
  int32_t count = 0;
  // CheckDateAndTime: the day of the month (0: any) and minutes of the day.
  int32_t date = 0;
  int32_t from_minute = 0;
  int32_t to_minute = 0;
  // CheckMagicStatus: on its attack target, not itself; holds when it has
  // (or, `is_true` false, has not) such a state.
  bool check_target = false;
  MagicStatus status = MagicStatus::Either;
  bool is_true = true;
};

// One action; as Condition, only the fields of its type are used.
struct Action {
  enum class Type : uint8_t {
    Other,  // one this server does not do yet: nothing happens
    HaltActions,
    SetAIVariable,
    PerformEmotion,
    MoveToRandomPosition,
    MoveToRandomSpawnLocation,
    MoveToRandomPositionOfSelectedCharacter,
    MoveAwayFromTarget,
    RunAway,
    AttackNearestCharacter,  // and AttackNearestCharacterDuplicate
    AttackSelectedCharacter,
    AttackTargetCharacter,
    MoveToNearbyCharacterByAbility,
    AttackTargetUsingAlliedMonsters,
    AttackTargetUsingNumberOfMonsters,
    SetPlayerKillFlag,  // value: the map (0 its own), more: on
    PerformSkill,
    MoveNearOwner,
    AttackOwnerIfNotAlly,
    CommitSuicide,
    GiveItemToOwner,  // value: the item (type × 1000 + id), count: how many
    // value: the NPC row, more: its caller its master, around, distance
    SpawnMonster,
    SpawnMonsterWithMasterType,
    SpawnMonsterAtPosition,
    SpawnMonsterAtPositionWithMasterType,
  };
  Type type = Type::Other;
  int32_t value = 0;  // Value, Emotion or Distance (m)
  Operation operation = Operation::Set;
  uint8_t variable = 0;
  bool running = false;  // IsRunning: at its run speed, not its walk speed
  Ability ability = Ability::Level;
  bool more = false;  // MoveToNearbyCharacterByAbility: the least, not the most; SetPlayerKillFlag: on
  int32_t count = 0;  // monsters called in
  // PerformSkill: the skill, on whom, and the NPC motion it casts with.
  uint16_t skill = 0;
  SkillTarget skill_target = SkillTarget::Self;
  int8_t motion = 0;
  // SpawnMonster...: around whom, and within how far (cm).
  Around around = Around::Self;
  int32_t distance = 0;
};

struct Rule {
  std::vector<Condition> conditions;
  std::vector<Action> actions;
};

struct Script {
  uint32_t idle_interval = 0;  // seconds between two Stop checks
  uint32_t damage_rate = 0;    // percent of hits checked once it fights
  std::array<std::vector<Rule>, event_count> rules;

  const std::vector<Rule>& on(Event event) const { return rules[static_cast<size_t>(event)]; }
};

using Scripts = std::map<uint16_t, Script>;

// The scripts of ai_db.json's rows, by id.
Scripts scripts_from_json(const nlohmann::json& rows);
// `dir`/ai_db.json's scripts; none without the file.
Scripts load_scripts(const std::filesystem::path& dir);

}  // namespace Ai
