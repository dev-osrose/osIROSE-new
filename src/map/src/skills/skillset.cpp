#include "skills/skillset.h"

#include "combat/battle_stats.h"
#include "components/basic_info.h"
#include "components/faction.h"
#include "game_data.h"

#include <algorithm>

namespace Skillset {
namespace {
constexpr size_t slots = page_size * pages;

const GameData& data_of(const Registry& registry) { return *registry.ctx<std::shared_ptr<const GameData>>(); }

uint16_t page_of(const SkillRow* row) { return std::min<uint16_t>(row ? row->page : 0, pages - 1); }

void put(Component::Skills& skills, uint16_t slot, uint16_t id, uint16_t level) {
  skills.skills[slot].set_id(id);
  skills.skills[slot].set_level(static_cast<uint8_t>(std::min<uint16_t>(std::max<uint16_t>(level, 1), 255)));
}

// The slot of the known skill of `id`'s family.
std::optional<uint16_t> slot_of_family(const Component::Skills& skills, const GameData& data, uint16_t id) {
  const auto wanted = family(data, id);
  for (uint16_t slot = 0; slot < slots; ++slot) {
    const auto held = skills.skills[slot].get_id();
    if (held != 0 && family(data, held) == wanted) return slot;
  }
  return std::nullopt;
}

enum class Need { None, Job, Skill, Ability };

// Whether a skill of `unions` is for a member of `union_id`: none listed is
// for anyone, else one up to the first 0 (Skill_CheckJOHAP).
bool union_ok(const std::array<uint16_t, 3>& unions, uint8_t union_id) {
  for (const auto u : unions) {
    if (u == 0) return u == unions.front();
    if (u == union_id) return true;
  }
  return false;
}

// What `row` asks past the points: jobs and unions, other skills, abilities.
Need needs(const Registry& registry, Entity entity, const SkillRow& row) {
  const auto& data = data_of(registry);
  const bool in_union = union_ok(row.unions, registry.get<Component::Faction>(entity).id);
  const auto job = registry.get<Component::BasicInfo>(entity).job;
  const bool job_ok = row.class_set == 0 || data.class_includes(static_cast<uint16_t>(row.class_set), job);
  if (!job_ok || !in_union) return Need::Job;
  const auto& skills = registry.get<Component::Skills>(entity);
  for (const auto& [skill, level] : row.needs_skills) {
    if (skill == 0) continue;
    const auto slot = slot_of_family(skills, data, skill);
    const auto* held = slot ? data.skill(skills.skills[*slot].get_id()) : nullptr;
    if (!held || held->level < level) return Need::Skill;
  }
  for (const auto& [ability, value] : row.needs_abilities) {
    if (ability != 0 && Battle::ability(registry, entity, ability).value_or(0) < value) return Need::Ability;
  }
  return Need::None;
}
}  // namespace

uint16_t family(const GameData& data, uint16_t id) {
  const auto* row = data.skill(id);
  return row && row->family != 0 ? row->family : id;
}

Component::Skills place(const std::vector<Stored>& stored, const GameData& data) {
  Component::Skills skills;
  std::vector<const Stored*> unplaced;
  for (const auto& skill : stored) {
    if (skill.slot && *skill.slot < slots && skills.skills[*skill.slot].get_id() == 0) {
      put(skills, *skill.slot, skill.id, skill.level);
    } else {
      unplaced.push_back(&skill);
    }
  }
  for (const auto* skill : unplaced) {
    if (const auto slot = free_slot(skills, page_of(data.skill(skill->id)))) put(skills, *slot, skill->id, skill->level);
  }
  return skills;
}

std::optional<uint16_t> free_slot(const Component::Skills& skills, uint16_t page) {
  for (uint16_t slot = page * page_size; slot < (page + 1) * page_size && slot < slots; ++slot) {
    if (skills.skills[slot].get_id() == 0) return slot;
  }
  return std::nullopt;
}

std::expected<uint16_t, LearnError> learn(Registry& registry, Entity entity, uint16_t id) {
  const auto& data = data_of(registry);
  const auto* row = data.skill(id);
  if (!row) return std::unexpected(LearnError::Invalid);
  auto& skills = registry.get<Component::Skills>(entity);
  if (slot_of_family(skills, data, id)) return std::unexpected(LearnError::Known);
  auto& points = registry.get<Component::BasicInfo>(entity).skillPoints;
  if (points < row->points) return std::unexpected(LearnError::NoPoints);
  switch (needs(registry, entity, *row)) {
    case Need::Job: return std::unexpected(LearnError::NeedJob);
    case Need::Skill: return std::unexpected(LearnError::NeedSkill);
    case Need::Ability: return std::unexpected(LearnError::NeedAbility);
    case Need::None: break;
  }
  const auto slot = free_slot(skills, page_of(row));
  if (!slot) return std::unexpected(LearnError::NoSlot);
  points -= row->points;
  put(skills, *slot, id, row->level);
  return *slot;
}

std::optional<uint16_t> grant(Registry& registry, Entity entity, uint16_t id) {
  const auto& data = data_of(registry);
  const auto* row = data.skill(id);
  if (!row) return std::nullopt;
  auto& skills = registry.get<Component::Skills>(entity);
  auto slot = slot_of_family(skills, data, id);
  if (!slot) slot = free_slot(skills, page_of(row));
  if (slot) put(skills, *slot, id, row->level);
  return slot;
}

std::optional<Forgotten> forget(Registry& registry, Entity entity, uint16_t id) {
  auto& skills = registry.get<Component::Skills>(entity);
  const auto slot = slot_of_family(skills, data_of(registry), id);
  if (!slot) return std::nullopt;
  const Forgotten gone{skills.skills[*slot].get_id(), *slot};
  skills.skills[*slot] = {};
  return gone;
}

std::vector<Forgotten> reset(Registry& registry, Entity entity) {
  const auto& data = data_of(registry);
  auto& skills = registry.get<Component::Skills>(entity);
  uint32_t back = 0;
  std::vector<Forgotten> forgotten;
  for (uint16_t slot = page_size; slot < slots; ++slot) {
    const auto id = skills.skills[slot].get_id();
    if (id == 0) continue;
    forgotten.push_back({id, slot});
    skills.skills[slot] = {};
    // This row's points and those of the levels below it.
    const auto top = family(data, id);
    for (uint16_t at = id; at > 0; --at) {
      const auto* row = data.skill(at);
      if (!row || family(data, at) != top) break;
      back += row->points;
    }
  }
  registry.get<Component::BasicInfo>(entity).skillPoints += back;
  return forgotten;
}

std::expected<void, LevelError> level_up(Registry& registry, Entity entity, uint16_t slot, uint16_t next) {
  const auto& data = data_of(registry);
  auto& skills = registry.get<Component::Skills>(entity);
  if (slot >= slots || skills.skills[slot].get_id() == 0) return std::unexpected(LevelError::Failed);
  const auto* current = data.skill(skills.skills[slot].get_id());
  const auto* row = data.skill(next);
  if (!current || !row || family(data, next) != family(data, skills.skills[slot].get_id()) ||
      row->level != current->level + 1) {
    return std::unexpected(LevelError::Failed);
  }
  auto& points = registry.get<Component::BasicInfo>(entity).skillPoints;
  if (points < row->points) return std::unexpected(LevelError::NoPoints);
  switch (needs(registry, entity, *row)) {
    case Need::Job: return std::unexpected(LevelError::NeedJob);
    case Need::Skill: return std::unexpected(LevelError::NeedSkill);
    case Need::Ability: return std::unexpected(LevelError::NeedAbility);
    case Need::None: break;
  }
  points -= row->points;
  put(skills, slot, next, row->level);
  return {};
}
}  // namespace Skillset
