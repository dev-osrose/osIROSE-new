#include "chat/shout_chat.h"

#include "chat_line.h"
#include "chat/muted.h"
#include "cli_shout_chat.h"
#include "components/basic_info.h"
#include "components/client.h"
#include "components/position.h"
#include "entity_system.h"
#include "outbox.h"
#include "srv_shout_chat.h"

#include <cmath>
#include <cstdlib>

using namespace RoseCommon::Packet;

std::vector<Entity> Chat::shout_range(EntitySystem& entitySystem, Entity entity) {
  auto& registry = entitySystem.registry();
  const auto here = registry.get<Component::Position>(entity);
  const auto size = entitySystem.game_data().sector_size_of(here.map);
  const auto sector = [size](float at) { return static_cast<long>(std::floor(at / size)); };
  std::vector<Entity> in_range;
  registry.view<Component::Client, Component::Position>().each([&](Entity other, const auto&, const auto& at) {
    if (at.map == here.map && std::labs(sector(at.x) - sector(here.x)) <= shout_sectors &&
        std::labs(sector(at.y) - sector(here.y)) <= shout_sectors) {
      in_range.push_back(other);
    }
  });
  return in_range;
}

void Chat::shout_chat(EntitySystem& entitySystem, Entity entity, const CliShoutChat& packet) {
  // Longer is dropped, as the original did: not cut, a shout carries far.
  if (packet.get_message().size() > Chat::max_line || Chat::muted(entitySystem.registry(), entity)) return;
  const auto& name = entitySystem.get_component<Component::BasicInfo>(entity).name;
  for (const auto listener : shout_range(entitySystem, entity)) {
    entitySystem.registry().ctx<Outbox>().send(Outbox::To::Entity, listener,
                                                SrvShoutChat::create(name, packet.get_message()));
  }
}

void Chat::announce_chat_srv(EntitySystem& entitySystem, Entity, const SrvAnnounceChat& packet) {
  entitySystem.send_map(packet);
}
