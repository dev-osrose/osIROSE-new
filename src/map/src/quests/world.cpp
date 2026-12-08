#include "quests/world.h"

#include "cmapclient.h"
#include "components/basic_info.h"
#include "components/client.h"
#include "components/owner.h"
#include "components/position.h"
#include "components/quests.h"
#include "entity_system.h"
#include "outbox.h"
#include "pk.h"
#include "quests/quest_db.h"
#include "quests/requests.h"
#include "srv_npc_event.h"
#include "srv_remove_object.h"

namespace QuestWorld {
namespace {
bool player(const Registry& registry, Entity entity) {
  return registry.valid(entity) && registry.all_of<Component::Client, Component::Quests>(entity);
}

const GameData::ZoneTriggers* triggers_of(EntitySystem& es, Entity entity) {
  const auto& all = es.game_data().zone_triggers;
  const auto at = all.find(es.registry().get<Component::Position>(entity).map);
  return at == all.end() ? nullptr : &at->second;
}
}  // namespace

void npc_died(EntitySystem& es, Entity killer, uint16_t npc_id) {
  auto& registry = es.registry();
  if (!player(registry, killer) || !es.game_data().death_triggers.contains(npc_id)) return;
  registry.emplace_or_replace<Component::EventNpc>(killer, npc_id);
  registry.ctx<Outbox>().send(Outbox::To::Entity, killer,
                              RoseCommon::Packet::SrvNpcEvent::create(static_cast<int16_t>(npc_id)));
}

void joined(EntitySystem& es, Entity entity) {
  auto& registry = es.registry();
  const auto* triggers = player(registry, entity) ? triggers_of(es, entity) : nullptr;
  if (!triggers || triggers->join.empty()) return;
  registry.emplace_or_replace<Component::Joining>(entity);
  QuestRequests::run(es, entity, QuestData::hash(triggers->join), std::nullopt);
  registry.remove<Component::Joining>(entity);
}

void pk_death(EntitySystem& es, Entity killer, Entity dead) {
  auto& registry = es.registry();
  // A summon's kill is its owner's.
  if (registry.valid(killer) && !player(registry, killer)) {
    const auto* owner = registry.try_get<Component::Owner>(killer);
    killer = owner ? owner->owner : entt::null;
  }
  if (!player(registry, killer) || !player(registry, dead) || !Pk::on(registry)) return;
  const auto* triggers = triggers_of(es, dead);
  if (!triggers) return;
  if (!triggers->kill.empty()) QuestRequests::trigger(es, killer, QuestData::hash(triggers->kill), std::nullopt);
  if (!triggers->dead.empty()) QuestRequests::trigger(es, dead, QuestData::hash(triggers->dead), std::nullopt);
}

void team_shown_again(EntitySystem& es, Entity entity) {
  auto& registry = es.registry();
  if (registry.all_of<Component::Joining>(entity)) return;
  auto& outbox = registry.ctx<Outbox>();
  outbox.send(Outbox::To::NearbyExceptMe, entity,
              RoseCommon::Packet::SrvRemoveObject::create(registry.get<Component::BasicInfo>(entity).id));
  outbox.send(Outbox::To::NearbyExceptMe, entity, CMapClient::create_srv_player_char(es, entity));
}
}  // namespace QuestWorld
