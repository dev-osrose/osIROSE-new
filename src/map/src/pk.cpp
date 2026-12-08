#include "pk.h"

#include "entity_system.h"

#include "game_data.h"
#include "outbox.h"
#include "srv_global_flags.h"

#include <memory>

namespace Pk {

void start(Registry& registry, uint16_t map) {
  const auto& pvp = registry.ctx<std::shared_ptr<const GameData>>()->pvp;
  const auto it = pvp.find(map);
  registry.set<Flag>(map, it != pvp.end() && from_start(it->second));
}

bool on(const Registry& registry) {
  const auto* flag = registry.try_ctx<Flag>();
  return flag && flag->on;
}

uint32_t flags(const Registry& registry) { return on(registry) ? pk_allowed : 0; }

void set(Registry& registry, uint16_t map, bool on) {
  auto* flag = registry.try_ctx<Flag>();
  if (flag && flag->map != map) {
    registry.ctx<Outbox>().send_to_map(map, RoseCommon::Packet::SrvGlobalFlags::create(on ? pk_allowed : 0));
    return;
  }
  if (!flag || flag->on == on) return;
  flag->on = on;
  registry.ctx<Outbox>().send(Outbox::To::Map, entt::null,
                              RoseCommon::Packet::SrvGlobalFlags::create(static_cast<int32_t>(flags(registry))));
}

void told(EntitySystem& es, Entity from, const RoseCommon::Packet::SrvGlobalFlags& packet) {
  auto& registry = es.registry();
  const auto* flag = registry.try_ctx<Flag>();
  if (from != entt::null || !flag) return;
  set(registry, flag->map, (static_cast<uint32_t>(packet.get_flags()) & pk_allowed) != 0);
}

}  // namespace Pk
