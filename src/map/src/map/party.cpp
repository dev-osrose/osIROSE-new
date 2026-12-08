#include "map/party.h"

#include "chat/muted.h"
#include "components/basic_info.h"
#include "components/level.h"
#include "components/life.h"
#include "components/magic.h"
#include "components/party.h"
#include "components/stamina.h"
#include "components/states.h"
#include "components/stats.h"
#include "entity_system.h"
#include "isc_party_event.h"
#include "outbox.h"
#include "skills/effects.h"
#include "srv_party_reply.h"
#include "utils/transfer_to_char_server.h"

using namespace RoseCommon::Packet;

void Party::request(EntitySystem& entitySystem, Entity entity, const CliPartyReq& packet) {
  auto& registry = entitySystem.registry();
  // An invite names the other player by its object id: only someone in view,
  // and alive (the original's BUSY).
  const bool invite = packet.get_type() == CliPartyReq::CREATE || packet.get_type() == CliPartyReq::JOIN;
  if (invite) {
    const auto other = entitySystem.get_entity_in_view(entity, static_cast<uint16_t>(packet.get_target()));
    const auto* life = other == entt::null ? nullptr : registry.try_get<Component::Life>(other);
    if (!life || life->hp <= 0) {
      registry.ctx<Outbox>().send(Outbox::To::Entity, entity,
                                  SrvPartyReply::create(life ? SrvPartyReply::BUSY : SrvPartyReply::NOT_FOUND,
                                                        packet.get_target()));
      return;
    }
  }
  Utils::transfer_to_char_server(entitySystem, entity, packet);
}

void Party::chat(EntitySystem& entitySystem, Entity entity, const CliPartyChat& packet) {
  if (Chat::muted(entitySystem.registry(), entity)) return;
  Utils::transfer_to_char_server(entitySystem, entity, packet);
}

namespace {
void fill_up(Registry& registry, Entity entity) {
  auto* life = registry.try_get<Component::Life>(entity);
  if (!life || life->hp <= 0) return;
  life->hp = life->maxHp;
  if (auto* magic = registry.try_get<Component::Magic>(entity)) magic->mp = magic->maxMp;
}
}  // namespace

void Party::isc_party(EntitySystem& entitySystem, Entity entity, const IscParty& packet) {
  auto& registry = entitySystem.registry();
  if (packet.get_party() == 0) {
    registry.remove<Component::Party>(entity);
    return;
  }
  const auto* before = registry.try_get<Component::Party>(entity);
  const bool new_here = !before || before->id != packet.get_party();
  // A new party level fills the living members up (CParty::LevelUP).
  if (!new_here && packet.get_level() > before->level) fill_up(registry, entity);
  Component::Party party{packet.get_party(), packet.get_leader(), packet.get_rule(), packet.get_level(),
                         packet.get_exp(), packet.get_average_level(), {}};
  for (const auto& m : packet.get_members()) party.members.push_back({m.get_char_id(), m.get_name()});
  registry.emplace_or_replace<Component::Party>(entity, party);
  // The others see it as it is here (a new object id, its health).
  if (new_here) tell_others(registry, entity);
}

void Party::warp_others(EntitySystem& entitySystem, Entity entity, uint16_t map, float x, float y) {
  auto& registry = entitySystem.registry();
  const auto* party = registry.try_get<Component::Party>(entity);
  if (!party) return;
  const auto me = registry.get<Component::BasicInfo>(entity).charId;
  for (const auto& m : party->members) {
    if (m.char_id == me) continue;
    if (const auto here = entitySystem.get_entity_from_name(m.name); here != entt::null) {
      entitySystem.teleport_entity(here, x, y, map);
    } else {
      registry.ctx<Outbox>().send_to_character(m.name, IscPartyWarp::create(map, x, y));
    }
  }
}

void Party::warp(EntitySystem& entitySystem, Entity entity, const IscPartyWarp& packet) {
  entitySystem.teleport_entity(entity, packet.get_x(), packet.get_y(), packet.get_map());
}

void Party::level_changed(EntitySystem& entitySystem, Entity entity) {
  auto& registry = entitySystem.registry();
  const auto& info = registry.get<Component::BasicInfo>(entity);
  entitySystem.send_to_char_server(
      IscPartyEvent::create(IscPartyEvent::LEVEL, registry.get<Component::Level>(entity).level, 0, 0), info.charId);
  tell_others(registry, entity);
}

void Party::tell_others(Registry& registry, Entity entity) {
  const auto* party = registry.try_get<Component::Party>(entity);
  if (!party) return;
  const auto me = registry.get<Component::BasicInfo>(entity).charId;
  for (const auto& m : party->members) {
    if (m.char_id != me) registry.ctx<Outbox>().send_to_character(m.name, SrvPartyMemberUpdate::create(row(registry, entity)));
  }
}

SrvPartyMemberUpdate::PartyMember Party::row(const Registry& registry, Entity entity) {
  SrvPartyMemberUpdate::PartyMember row;
  const auto& info = registry.get<Component::BasicInfo>(entity);
  row.set_tag(info.charId).set_id(info.id).set_name(info.name);
  if (const auto* life = registry.try_get<Component::Life>(entity)) {
    row.set_hp(static_cast<uint32_t>(std::max(life->hp, 0))).set_max_hp(static_cast<uint32_t>(std::max(life->maxHp, 0)));
  }
  if (const auto* stats = registry.try_get<Component::Stats>(entity)) row.set_con(stats->con);
  if (const auto* stamina = registry.try_get<Component::Stamina>(entity)) {
    row.set_stamina(static_cast<int16_t>(std::min<uint16_t>(stamina->stamina, INT16_MAX)));
  }
  if (const auto* states = registry.try_get<Component::States>(entity)) row.set_status(Effects::shown(*states).first);
  return row;
}
