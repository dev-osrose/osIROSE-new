#include "quests/resets.h"

#include "combat/battle_stats.h"
#include "components/basic_info.h"
#include "components/character_graphics.h"
#include "components/level.h"
#include "components/stats.h"
#include "game_data.h"
#include "hotbar.h"
#include "skills/learning.h"

#include <algorithm>
#include <memory>
#include <ranges>

namespace QuestResets {
bool stats(Registry& registry, Entity entity) {
  const auto& data = *registry.ctx<std::shared_ptr<const GameData>>();
  const auto start = data.starting_stats.find(registry.get<Component::CharacterGraphics>(entity).race);
  if (start == data.starting_stats.end()) return false;
  // In float, as the client works it out.
  const float level = std::max<uint16_t>(registry.get<Component::Level>(entity).level, 1);
  const float points = (level - 1) * (level + 24) * 0.4f + (level - 1) * 0.8f + 0.5f;
  registry.get<Component::BasicInfo>(entity).statPoints = static_cast<uint32_t>(points);
  auto& s = registry.get<Component::Stats>(entity);
  std::tie(s.str, s.dex, s.int_, s.con, s.charm, s.sense) =
      std::tie(start->second[0], start->second[1], start->second[2], start->second[3], start->second[4],
               start->second[5]);
  Battle::refresh(registry, entity);
  return true;
}

bool skills(Registry& registry, Entity entity) {
  const auto forgotten = Skillset::reset(registry, entity);
  Hotbars::skill_slots_freed(
      registry, entity, forgotten | std::views::transform(&Skillset::Forgotten::slot) | std::ranges::to<std::vector>());
  Skillset::changed(registry, entity);
  return true;
}
}  // namespace QuestResets
