#include "quests/timers.h"

#include "components/basic_info.h"
#include "components/client.h"
#include "components/quests.h"
#include "entity_system.h"
#include "quests/requests.h"

#include <utility>

namespace QuestTimers {
void run(EntitySystem& es, Clock::time_point now) {
  auto& registry = es.registry();
  for (const auto& queued : std::exchange(registry.ctx<ZoneRuns>().runs, {})) {
    std::vector<Entity> players;
    for (const auto entity : registry.view<Component::Client, Component::Quests, Component::BasicInfo>()) {
      if (queued.team == 0 || registry.get<Component::BasicInfo>(entity).teamId == queued.team) {
        players.push_back(entity);
      }
    }
    for (const auto player : players) {
      if (registry.valid(player)) QuestRequests::trigger(es, player, queued.hash, std::nullopt);
    }
  }
  std::vector<std::pair<Entity, uint32_t>> due;
  for (const auto [npc, later] : registry.view<const Later>().each()) {
    if (later.due <= now) due.emplace_back(npc, later.hash);
  }
  for (const auto [npc, hash] : due) {
    registry.remove<Later>(npc);
    QuestRequests::run_alone(es, npc, hash);
  }
}
}  // namespace QuestTimers
