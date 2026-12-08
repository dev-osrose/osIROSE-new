#include "skills/skill_row.h"

#include <algorithm>
#include <limits>

namespace {
// LIST_SKILL's columns (IO_Skill.h).
constexpr size_t family_column = 1, level_column = 2, points_column = 3, page_column = 4, kind_column = 5;
constexpr size_t range_column = 6, filter_column = 7, scope_column = 8, power_column = 9, harm_column = 10;
constexpr size_t states_column = 11, success_column = 13, duration_column = 14, damage_type_column = 15;
constexpr size_t costs_column = 16, cooldown_column = 20, changes_column = 21, cooldown_group_column = 27;
constexpr size_t summon_column = 28, after_column = 29, weapons_column = 30, class_column = 35;
constexpr size_t unions_column = 36, needs_skills_column = 39, needs_abilities_column = 45;
constexpr size_t casting_column = 52, money_column = 85, ride_column = 86;
}  // namespace

std::optional<SkillRow> SkillRow::of(const std::vector<int32_t>& values) {
  const auto at = [&values](size_t c) { return c < values.size() ? values[c] : 0; };
  const auto u = [&at](size_t c) {
    return static_cast<uint16_t>(std::clamp(at(c), 0, static_cast<int32_t>(std::numeric_limits<uint16_t>::max())));
  };
  if (u(kind_column) == 0) return std::nullopt;
  SkillRow s;
  s.kind = u(kind_column);
  s.level = u(level_column);
  s.power = at(power_column);
  for (size_t n = 0; n < s.costs.size(); ++n) s.costs[n] = {u(costs_column + 2 * n), at(costs_column + 2 * n + 1)};
  s.family = u(family_column);
  s.points = static_cast<uint32_t>(std::max(at(points_column), 0));
  s.page = u(page_column);
  s.range = at(range_column);
  s.target_filter = u(filter_column);
  s.scope = at(scope_column);
  s.harm = at(harm_column) != 0;
  s.states = {u(states_column), u(states_column + 1)};
  s.success_ratio = at(success_column);
  s.duration = at(duration_column);
  s.damage_type = u(damage_type_column);
  s.cooldown = at(cooldown_column);
  for (size_t n = 0; n < s.changes.size(); ++n) {
    const auto c = changes_column + 3 * n;
    s.changes[n] = {u(c), at(c + 1), at(c + 2)};
  }
  s.cooldown_group = u(cooldown_group_column);
  s.summon = u(summon_column);
  s.after = u(after_column);
  for (size_t n = 0; n < s.weapons.size(); ++n) s.weapons[n] = u(weapons_column + n);
  s.class_set = at(class_column);
  for (size_t n = 0; n < s.unions.size(); ++n) s.unions[n] = u(unions_column + n);
  for (size_t n = 0; n < s.needs_skills.size(); ++n) {
    s.needs_skills[n] = {u(needs_skills_column + 2 * n), u(needs_skills_column + 2 * n + 1)};
  }
  for (size_t n = 0; n < s.needs_abilities.size(); ++n) {
    s.needs_abilities[n] = {u(needs_abilities_column + 2 * n), at(needs_abilities_column + 2 * n + 1)};
  }
  s.casting_motion = u(casting_column);
  s.casting_speed = at(casting_column + 1);
  s.casting_repeat = u(casting_column + 2);
  s.casting_repeats = at(casting_column + 3);
  s.level_up_money = at(money_column);
  s.ride_status = u(ride_column);
  return s;
}
