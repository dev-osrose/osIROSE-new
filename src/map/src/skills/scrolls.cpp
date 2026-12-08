#include "skills/scrolls.h"

#include "combat/weight.h"
#include "components/magic.h"
#include "components/position.h"
#include "entity_system.h"
#include "game_data.h"
#include "skills/cast_self.h"
#include "skills/cast_target.h"
#include "skills/cooldowns.h"

#include <algorithm>
#include <array>
#include <memory>

namespace SkillCast {
namespace {
// Skill kinds (skill_table column 5).
constexpr uint16_t emotion = 16;  // nothing for the server to do
constexpr uint16_t warp = 18;     // to another map (SKILL_TYPE_18)
// Target skills a scroll casts on the object it names.
constexpr std::array<uint16_t, 6> target_kinds{3, 6, 9, 11, 13, 20};
// A return scroll costs this share of the weight carried in MP.
constexpr float warp_mp_per_weight = 0.05f;
// Its spot is in meters.
constexpr float meter = 1000.f;

// A return scroll: to its map and spot (columns 21 to 23), only from a map
// of its planet (column 6), for 5 % of the weight carried in MP.
ScrollRead warp_scroll(Registry& registry, Entity entity, const GameData::Skill& row) {
  const auto& data = *registry.ctx<std::shared_ptr<const GameData>>();
  const auto planet = data.planet(registry.get<Component::Position>(entity).map);
  if (!planet || *planet != row.range) return {};
  const auto need = static_cast<int32_t>(static_cast<float>(Battle::weight(registry, entity)) * warp_mp_per_weight);
  auto& mp = registry.get<Component::Magic>(entity).mp;
  if (mp < need) return {};
  mp -= need;
  const auto& to = row.changes[0];
  return {true, Warp{static_cast<float>(to.value) * meter, static_cast<float>(to.rate) * meter, to.ability}};
}
}  // namespace

ScrollRead read_scroll(EntitySystem& es, Entity entity, uint16_t skill, std::optional<uint16_t> target,
                       std::chrono::steady_clock::time_point now) {
  const auto* row = es.registry().ctx<std::shared_ptr<const GameData>>()->skill(skill);
  if (!row) return {};
  if (row->kind == warp) return warp_scroll(es.registry(), entity, *row);
  if (row->kind == emotion) return {true};
  if (std::ranges::find(target_kinds, row->kind) != target_kinds.end()) {
    return {target && cast_target_skill(es, entity, *target, skill, Cooldowns::scroll_slot, now)};
  }
  return {cast_self_skill(es, entity, skill, Cooldowns::scroll_slot, now)};
}
}  // namespace SkillCast
