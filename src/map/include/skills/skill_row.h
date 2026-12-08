#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

// One row of the skill table (skill_table.json, LIST_SKILL.STB): a skill at
// one level, each cell at its game column (IO_Skill.h's SKILL_* macros).
struct SkillRow {
  // An ability (AT_*) changed by a value and a rate in percent.
  struct Change {
    uint16_t ability = 0;
    int32_t value = 0;
    int32_t rate = 0;
    bool operator==(const Change&) const = default;
  };

  uint16_t kind = 0;  // SKILL_TYPE: 15 passive
  uint16_t level = 0;
  int32_t power = 0;  // a crafting skill's making number
  // What using it costs: (ability, value), per slot.
  std::array<std::pair<uint16_t, int32_t>, 2> costs{};
  uint16_t family = 0;  // the row of the skill at level 1: every level shares it
  uint32_t points = 0;  // skill points to learn this row, or to level up to it
  uint16_t page = 0;    // skill window page 0 to 3
  int32_t range = 0;
  uint16_t target_filter = 0;
  int32_t scope = 0;
  bool harm = false;
  std::array<uint16_t, 2> states{};  // status_db rows applied, per state slot
  int32_t success_ratio = 0;
  int32_t duration = 0;
  uint16_t damage_type = 0;
  int32_t cooldown = 0;  // units of 0.2 s
  std::array<Change, 2> changes{};  // what it raises (buffs, passives), positions kept
  uint16_t cooldown_group = 0;
  uint16_t summon = 0;
  uint16_t after = 0;
  std::array<uint16_t, 5> weapons{};  // weapon kinds it may be used with; all 0 for any
  int32_t class_set = 0;              // the class table row of the jobs that may learn it
  std::array<uint16_t, 3> unions{};
  std::array<std::pair<uint16_t, uint16_t>, 3> needs_skills{};    // (skill, level)
  std::array<std::pair<uint16_t, int32_t>, 2> needs_abilities{};  // (ability, value)
  uint16_t casting_motion = 0;
  int32_t casting_speed = 0;
  uint16_t casting_repeat = 0;
  int32_t casting_repeats = 0;
  int32_t level_up_money = 0;
  uint16_t ride_status = 0;  // 0 anyone, 1 on foot, 2 on a cart, 4 in castle gear

  // Kinds (skill_table column 5).
  static constexpr uint16_t self_duration = 8;   // a lasting buff on oneself
  static constexpr uint16_t self_instant = 10;   // an instant HP or MP change on oneself
  static constexpr uint16_t target_instant = 11;  // the same on a target
  static constexpr uint16_t self_state = 12;     // a state on oneself
  static constexpr uint16_t passive = 15;
  bool is_passive() const { return kind == passive; }

  // The row from its cells; nothing for a row without a type (no skill).
  static std::optional<SkillRow> of(const std::vector<int32_t>& values);
};
