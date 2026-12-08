#include "skills/cooldowns.h"

#include "components/skill_times.h"

#include <algorithm>

namespace Cooldowns {
namespace {
// Least time between two skills (SKILL_DELAY_TIME).
constexpr auto skill_delay = std::chrono::milliseconds(500);
// A cooldown's unit, and what is let off it.
constexpr auto cooldown_unit = std::chrono::milliseconds(200);
constexpr auto cooldown_slack = std::chrono::milliseconds(100);
}  // namespace

bool ready(const Registry& registry, Entity entity, uint16_t slot, const GameData::Skill& row, Clock::time_point now) {
  const auto* times = registry.try_get<Component::SkillTimes>(entity);
  if (!times) return true;
  const Clock::duration wait = std::max(row.cooldown * cooldown_unit - cooldown_slack, std::chrono::milliseconds{0});
  const auto since = [&](const std::map<uint16_t, Clock::time_point>& when, uint16_t key) {
    const auto it = when.find(key);
    return it == when.end() || now - it->second >= wait;
  };
  return (!times->last || now - *times->last >= skill_delay) && since(times->slots, slot) &&
         (row.cooldown_group == 0 || since(times->groups, row.cooldown_group));
}

void stamp(Registry& registry, Entity entity, uint16_t slot, const GameData::Skill& row, Clock::time_point now) {
  auto& times = registry.get_or_emplace<Component::SkillTimes>(entity);
  times.last = now;
  times.slots[slot] = now;
  if (row.cooldown_group != 0) times.groups[row.cooldown_group] = now;
}
}  // namespace Cooldowns
