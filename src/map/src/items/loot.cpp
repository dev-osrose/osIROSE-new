#include "items/loot.h"

#include "components/basic_info.h"
#include "components/field_item.h"
#include "components/inventory.h"
#include "components/item.h"
#include "components/life.h"
#include "components/lua.h"
#include "components/party.h"
#include "components/position.h"
#include "components/stats.h"
#include "components/level.h"
#include "entity_system.h"
#include "items/bag.h"
#include "logconsole.h"
#include "map/party_loot.h"
#include "outbox.h"
#include "srv_pickup_item_reply.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace Items {
namespace {
using namespace RoseCommon::Packet;
using Result = SrvPickupItemReply::PickupItemResult;

// How far from the monster a drop lands, each way.
constexpr int32_t drop_spread = 100;

bool alive(const Registry& registry, Entity entity) {
  const auto* life = registry.try_get<Component::Life>(entity);
  return life && life->hp > 0;
}

float distance(const Component::Position& a, const Component::Position& b) {
  return std::hypot(a.x - b.x, a.y - b.y);
}

// Off the ground: out of view, its id given back.
void take_away(Registry& registry, Entity field) {
  registry.remove<Component::Position>(field);
  registry.remove<Component::FieldItem>(field);
  registry.remove<Component::BasicInfo>(field);
}

void reply(Registry& registry, Entity who, uint16_t id, Result result, size_t slot = 0, Entity held = entt::null,
           const EntitySystem* es = nullptr) {
  auto packet = SrvPickupItemReply::create(result);
  packet.set_id(id);
  packet.set_slot(static_cast<uint16_t>(slot));
  if (es && held != entt::null) packet.set_item(es->item_to_item<SrvPickupItemReply>(held));
  registry.ctx<Outbox>().send(Outbox::To::Entity, who, std::move(packet));
}
}  // namespace

void record_hit(Registry& registry, Entity monster, Entity player, Clock::time_point now) {
  auto& hits = registry.get_or_emplace<Component::Hitters>(monster).hits;
  const auto it = std::find_if(hits.begin(), hits.end(), [player](const auto& hit) { return hit.player == player; });
  if (it == hits.end()) {
    hits.push_back({player, now, now});
  } else {
    it->last = now;
  }
}

Entity loot_owner(const Registry& registry, Entity monster, Clock::time_point now) {
  const auto* hitters = registry.try_get<Component::Hitters>(monster);
  if (!hitters) return entt::null;
  const Component::Hitters::Hit* owner = nullptr;
  for (const auto& hit : hitters->hits) {
    if (now - hit.last >= recent_hit || !registry.valid(hit.player) || !alive(registry, hit.player)) continue;
    if (!owner || hit.first < owner->first) owner = &hit;
  }
  return owner ? owner->player : entt::null;
}

Entity lay_loot(EntitySystem& es, Entity monster, Entity owner, const Drop& drop, Clock::time_point now,
                const Battle::Roll& roll) {
  auto& registry = es.registry();
  const auto field = drop.type == money_type ? es.create_zuly(drop.count) : es.create_item(drop.type, drop.id, drop.count);
  if (field == entt::null) return entt::null;
  if (drop.type != money_type) {
    auto& item = registry.get<Component::Item>(field);
    item.gemOpt = drop.gem_opt;
    item.isAppraised = drop.appraised;
    if (drop.life) {
      item.life = drop.life;
      item.durability = drop.durability;
    }
  }
  Component::BasicInfo info{};
  info.id = es.get_free_id();
  registry.emplace<Component::BasicInfo>(field, info);
  const auto* party = owner == entt::null ? nullptr : registry.try_get<Component::Party>(owner);
  registry.emplace<Component::FieldItem>(field, owner, now + owned_for, now + lies_for, party ? party->id : 0u);
  // Placed without being shown: the kill packet shows it.
  auto at = registry.get<Component::Position>(monster);
  at.x += static_cast<float>(roll(2 * drop_spread + 1) - 1 - drop_spread);
  at.y += static_cast<float>(roll(2 * drop_spread + 1) - 1 - drop_spread);
  registry.emplace<Component::Position>(field, at);
  return field;
}

SrvDamage::DroppedItem dropped(const EntitySystem& es, Entity field) {
  const auto& at = es.get_component<Component::Position>(field);
  const auto owner = es.get_component<Component::FieldItem>(field).owner;
  SrvDamage::DroppedItem shown;
  shown.set_x(at.x);
  shown.set_y(at.y);
  shown.set_item(es.item_to_item<SrvDamage>(field));
  shown.set_id(es.get_component<Component::BasicInfo>(field).id);
  if (es.is_valid(owner)) shown.set_ownerId(es.get_component<Component::BasicInfo>(owner).id);
  return shown;
}

std::optional<SrvDamage::DroppedItem> drop_loot(EntitySystem& es, Entity monster, Clock::time_point now,
                                                const Battle::Roll& roll) {
  auto& registry = es.registry();
  const auto owner = loot_owner(registry, monster, now);
  const auto* lua = registry.try_get<Component::NpcLua>(monster);
  const auto npc = lua ? lua->data.lock() : nullptr;
  if (owner == entt::null || !npc) return std::nullopt;
  const Killer killer{registry.get<Component::Level>(owner).level, registry.get<Component::Stats>(owner).charm, 0};
  const MonsterDrops drops{npc->get_level(), npc->get_drop_type(), npc->get_drop_money(), npc->get_drop_item()};
  const auto drop = roll_drop(killer, drops, registry.get<Component::Position>(monster).map, es.game_data(), roll);
  if (!drop) return std::nullopt;
  const auto field = lay_loot(es, monster, owner, *drop, now, roll);
  if (field == entt::null) return std::nullopt;
  return dropped(es, field);
}

void pickup(EntitySystem& es, Entity entity, uint16_t item_id, Clock::time_point now) {
  auto& registry = es.registry();
  const auto field = es.get_entity_from_id(item_id);
  const auto* item = field == entt::null ? nullptr : registry.try_get<Component::FieldItem>(field);
  if (!item || !alive(registry, entity)) return reply(registry, entity, item_id, Result::NO_ITEM);
  // Out of reach is as good as not there; far past what lag explains, it
  // was asked for from where it could not be seen.
  const auto away = distance(registry.get<Component::Position>(entity), registry.get<Component::Position>(field));
  if (away > cheat_range) {
    if (auto logger = Core::CLog::GetLogger(Core::log_type::GENERAL).lock()) {
      logger->warn("[Packet Injection] pickup of item {} from {} cm by {}", item_id, away,
                   registry.get<Component::BasicInfo>(entity).name);
    }
  }
  if (away > pickup_range) return reply(registry, entity, item_id, Result::NO_ITEM);
  // The owner's party, as it was at the kill, shares the owner's minute.
  const auto* party = registry.try_get<Component::Party>(entity);
  const bool party_right = item->party != 0 && party && party->id == item->party && now < item->free_at;
  if (item->owner != entt::null && item->owner != entity && now < item->free_at && !party_right) {
    return reply(registry, entity, item_id, Result::NOT_OWNER);
  }
  if (party_right && Party::pickup(es, entity, field, item_id)) return;
  give(es, entity, field, item_id);
}

void take_up(Registry& registry, Entity field) {
  take_away(registry, field);
  registry.destroy(field);
}

bool give(EntitySystem& es, Entity receiver, Entity field, uint16_t item_id) {
  auto& registry = es.registry();
  auto& inventory = registry.get<Component::Inventory>(receiver);
  const auto& held = registry.get<Component::Item>(field);
  if (held.is_zuly) {
    const auto room = static_cast<uint64_t>(std::numeric_limits<int64_t>::max() - inventory.zuly);
    inventory.zuly += static_cast<int64_t>(std::min<uint64_t>(held.count, room));
    reply(registry, receiver, item_id, Result::OK, 0, field, &es);
    take_up(registry, field);
    return true;
  }
  const auto slot = room_for(registry, receiver, registry.get<RoseCommon::ItemDef>(field), held.count);
  if (!slot) {
    reply(registry, receiver, item_id, Result::INVENTORY_FULL);
    return false;
  }
  take_away(registry, field);
  if (const auto stack = inventory.items[*slot]; stack != entt::null) {
    registry.get<Component::Item>(stack).count += held.count;
    registry.destroy(field);
  } else {
    inventory.items[*slot] = field;
  }
  reply(registry, receiver, item_id, Result::OK, *slot, inventory.items[*slot], &es);
  return true;
}

void pickup_item_packet(EntitySystem& es, Entity entity, const CliPickupItemReq& packet) {
  pickup(es, entity, packet.get_item_id(), Clock::now());
}

void tidy_loot(EntitySystem& es, Clock::time_point now) {
  auto& registry = es.registry();
  std::vector<Entity> gone;
  registry.view<Component::FieldItem>().each([&](auto field, const auto& item) {
    if (now >= item.gone_at) gone.push_back(field);
  });
  for (const auto field : gone) take_up(registry, field);
}
}  // namespace Items
