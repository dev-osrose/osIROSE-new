#include "quests/requests.h"

#include "components/basic_info.h"
#include "components/event_object.h"
#include "components/npc.h"
#include "components/position.h"
#include "components/quests.h"
#include "entity_system.h"
#include "logconsole.h"
#include "map/party.h"
#include "outbox.h"
#include "srv_quest_data_reply.h"
#include "world_clock.h"

namespace QuestRequests {
namespace {
using RoseCommon::Packet::CliQuestDataReq;
using Reply = RoseCommon::Packet::SrvQuestDataReply;

void reply(Registry& registry, Entity entity, Reply::QuestDataResult result, uint8_t slot, int32_t id) {
  registry.ctx<Outbox>().send(Outbox::To::Entity, entity, Reply::create(result, slot, id));
}
}  // namespace

void request(EntitySystem& es, Entity entity, const CliQuestDataReq& packet) {
  auto& registry = es.registry();
  const auto slot = packet.get_slot();
  const auto id = packet.get_id();
  switch (packet.get_type()) {
    case CliQuestDataReq::REMOVE: {
      auto& quests = registry.get<Component::Quests>(entity).quests;
      const bool removed = slot < quests.size() && id > 0 && quests[slot].id == id;
      if (removed) quests[slot] = {};
      reply(registry, entity, removed ? Reply::REMOVE_SUCCESS : Reply::REMOVE_FAIL, slot, id);
      return;
    }
    case CliQuestDataReq::TRIGGER: {
      const auto hash = static_cast<uint32_t>(id);
      if (es.game_data().quests.server_only(hash)) {
        if (auto log = Core::CLog::GetLogger(Core::log_type::GENERAL).lock()) {
          log->warn("{} asked for trigger {}, which only the server runs",
                    registry.get<Component::BasicInfo>(entity).name, hash);
        }
        return;
      }
      trigger(es, entity, hash, npc_reach);
      return;
    }
    default:
      reply(registry, entity, Reply::ADD_FAIL, slot, id);
  }
}

QuestEngine::Context context(EntitySystem& es, Entity entity, std::optional<float> reach) {
  auto& registry = es.registry();
  QuestEngine::Context ctx;
  ctx.world_time = es.get_world_time();
  ctx.reach = reach;
  ctx.roll = Battle::dice();
  const auto map = registry.get<Component::Position>(entity).map;
  ctx.zone_time = WorldClock::zone_time(es.game_data(), map, ctx.world_time);
  for (const auto [npc_entity, npc, pos] : registry.view<Component::Npc, Component::Position>().each()) {
    if (pos.map == map) ctx.npcs.push_back({npc.id, pos.x, pos.y});
  }
  for (const auto [event, object, pos] : registry.view<Component::EventObject, Component::Position>().each()) {
    if (pos.map == map) ctx.events.push_back({event, object.block_x, object.block_y, object.event_id, pos.x, pos.y});
  }
  return ctx;
}

QuestEngine::Ran run(EntitySystem& es, Entity entity, uint32_t hash, std::optional<float> reach) {
  auto ctx = context(es, entity, reach);
  if (const auto* event = es.registry().try_get<Component::EventNpc>(entity)) {
    ctx.event_npc = event->npc;
    es.registry().remove<Component::EventNpc>(entity);
  }
  return QuestEngine::run(es, entity, hash, ctx);
}

QuestEngine::Ran run_alone(EntitySystem& es, Entity npc, uint32_t hash) {
  auto ctx = context(es, npc, std::nullopt);
  ctx.alone = true;
  return QuestEngine::run(es, npc, hash, ctx);
}

QuestEngine::Outcome trigger(EntitySystem& es, Entity entity, uint32_t hash, std::optional<float> reach) {
  using QuestEngine::Outcome;
  auto& registry = es.registry();
  const auto ran = run(es, entity, hash, reach);
  if (ran.outcome == Outcome::Success) {
    reply(registry, entity, Reply::TRIGGER_SUCCESS, 0, static_cast<int32_t>(ran.hash));
  } else if (ran.outcome == Outcome::Failed) {
    reply(registry, entity, Reply::TRIGGER_FAIL, 0, static_cast<int32_t>(hash));
  }
  // Last: the move takes the player away, after its party for a party's warp.
  if (ran.teleport) {
    const auto& to = *ran.teleport;
    if (to.party) Party::warp_others(es, entity, to.map, to.x, to.y);
    es.teleport_entity(entity, to.x, to.y, to.map);
  }
  return ran.outcome;
}
}  // namespace QuestRequests
