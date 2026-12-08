#include "systems/call_in.h"

#include "components/basic_info.h"
#include "components/call_in.h"
#include "components/caller.h"
#include "entity_system.h"

#include <vector>

namespace Systems::CallIn {
namespace {
constexpr int npc_type_not_a_monster = 900;  // NPC_TYPE 900 and up: no monster

bool is_monster(const EntitySystem& es, uint16_t npc) {
  const auto row = es.npc_data(npc);
  return row && row->get_npc_type() < npc_type_not_a_monster && row->get_hp() > 0;
}
}  // namespace

void queue(Registry& registry, uint16_t npc, uint16_t map, float x, float y, Entity caller, Clock::time_point due) {
  registry.emplace<Component::CallIn>(registry.create(), npc, map, x, y, caller, due);
}

void arrive(EntitySystem& es, Clock::time_point now) {
  auto& registry = es.registry();
  std::vector<Entity> due;
  for (const auto [call, c] : registry.view<const Component::CallIn>().each()) {
    if (c.due <= now) due.push_back(call);
  }
  for (const auto call : due) {
    const auto c = registry.get<Component::CallIn>(call);
    registry.destroy(call);
    if (!is_monster(es, c.npc)) continue;
    const auto owned = [&c](Registry& r, Entity e) {
      if (c.team != 0) r.get<Component::BasicInfo>(e).teamId = c.team;
      if (!r.valid(c.caller)) return;
      r.emplace<Component::Caller>(e, c.caller);
      r.get<Component::BasicInfo>(e).teamId = r.get<Component::BasicInfo>(c.caller).teamId;
    };
    es.spawn_mob(c.npc, c.map, c.x, c.y, owned);
  }
}
}  // namespace Systems::CallIn
