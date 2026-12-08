#include "skills/area.h"

#include "components/basic_info.h"
#include "components/life.h"
#include "components/position.h"
#include "entity_system.h"
#include "skills/filter.h"
#include "skills/skill_effect.h"
#include "skills/skill_hit.h"
#include "skills/state_system.h"

#include <algorithm>
#include <cmath>

namespace Area {
std::vector<Entity> in_scope(const Registry& registry, Entity caster, float x, float y,
                             const GameData::Skill& row) {
  const auto map = registry.get<Component::Position>(caster).map;
  const auto scope = static_cast<float>(std::max(row.scope, 0));
  std::vector<std::pair<uint16_t, Entity>> found;
  registry.view<const Component::BasicInfo, const Component::Position, const Component::Life>().each(
      [&](Entity entity, const auto& info, const auto& at, const auto& life) {
        if (at.map != map || life.hp <= 0 || std::hypot(at.x - x, at.y - y) > scope) return;
        if (SkillFilter::reaches(registry, caster, entity, row.target_filter)) found.emplace_back(info.id, entity);
      });
  std::ranges::sort(found);
  std::vector<Entity> reached;
  for (const auto& [id, entity] : found) reached.push_back(entity);
  return reached;
}

void damage_around(EntitySystem& es, Entity caster, float x, float y, uint16_t skill, const GameData::Skill& row,
                   Clock::time_point now) {
  auto& registry = es.registry();
  for (const auto target : in_scope(registry, caster, x, y, row)) {
    // An earlier hit of this cast may have ended it.
    if (registry.valid(target) && registry.get<Component::Life>(target).hp > 0) {
      SkillHit::area_hit(es, caster, target, skill, row, now);
    }
  }
}

bool effect_around(Registry& registry, Entity caster, float x, float y, uint16_t skill, const GameData::Skill& row,
                   Clock::time_point now) {
  bool caster_changed = false;
  for (const auto recipient : in_scope(registry, caster, x, y, row)) {
    if (!(SkillHit::effect_on(registry, caster, recipient, skill, row, false, now) & SkillEffect::state_bits(row))) {
      continue;
    }
    if (recipient == caster) {
      caster_changed = true;
    } else {
      Effects::stats_changed(registry, recipient);
    }
  }
  return caster_changed;
}
}  // namespace Area
