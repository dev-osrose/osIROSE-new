#include "chat/allied_chat.h"

#include "chat_line.h"
#include "chat/muted.h"
#include "chat/shout_chat.h"
#include "components/basic_info.h"
#include "entity_system.h"
#include "outbox.h"
#include "srv_allied_chat.h"
#include "srv_allied_shout_chat.h"

using namespace RoseCommon::Packet;

namespace {
// The speaker's team (an exact match, as SendTeamPacketToSECTOR) of `around`.
std::vector<Entity> on_team(const Registry& registry, Entity speaker, const std::vector<Entity>& around) {
  const auto team = registry.get<Component::BasicInfo>(speaker).teamId;
  std::vector<Entity> mates;
  for (const auto other : around) {
    const auto* info = registry.try_get<Component::BasicInfo>(other);
    if (info && info->teamId == team) mates.push_back(other);
  }
  return mates;
}
}  // namespace

void Chat::allied_chat(EntitySystem& entitySystem, Entity entity, const CliAlliedChat& packet) {
  auto& registry = entitySystem.registry();
  if (Chat::muted(registry, entity)) return;
  const auto& info = registry.get<Component::BasicInfo>(entity);
  auto around = entitySystem.get_nearby(entity);
  around.push_back(entity);
  for (const auto mate : on_team(registry, entity, around)) {
    auto said = SrvAlliedChat::create(Chat::line(packet.get_message()));
    said.set_object_id(info.id).set_team(static_cast<uint32_t>(info.teamId));
    registry.ctx<Outbox>().send(Outbox::To::Entity, mate, std::move(said));
  }
}

void Chat::allied_shout(EntitySystem& entitySystem, Entity entity, const CliAlliedShoutChat& packet) {
  auto& registry = entitySystem.registry();
  if (packet.get_message().size() > Chat::max_line || Chat::muted(registry, entity)) return;
  const auto& info = registry.get<Component::BasicInfo>(entity);
  for (const auto mate : on_team(registry, entity, shout_range(entitySystem, entity))) {
    registry.ctx<Outbox>().send(
        Outbox::To::Entity, mate,
        SrvAlliedShoutChat::create(static_cast<uint32_t>(info.teamId), info.name, packet.get_message()));
  }
}
