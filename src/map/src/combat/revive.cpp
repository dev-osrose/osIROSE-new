#include "combat/revive.h"

#include "components/basic_info.h"
#include "components/life.h"
#include "components/player_spawn.h"
#include "components/position.h"
#include "components/revive_point.h"
#include "entity_system.h"
#include "game_data.h"
#include "outbox.h"
#include "skills/control.h"

#include <algorithm>
#include <limits>
#include <map>
#include <memory>
#include <optional>

using RoseCommon::Packet::CliReviveReq;

namespace Battle {
using Clock = std::chrono::steady_clock;
namespace {
using Spawn = Component::PlayerSpawn;

// The point of type `type` on `pos`'s map nearest to it.
std::optional<Place> nearest(const Registry& registry, Spawn::Type type, const Component::Position& pos) {
  std::optional<Place> best;
  float best_distance = std::numeric_limits<float>::max();
  for (const auto [point, spawn, at] : registry.view<const Spawn, const Component::Position>().each()) {
    if (spawn.type != type || at.map != pos.map) continue;
    const float dx = at.x - pos.x, dy = at.y - pos.y;
    if (const float distance = dx * dx + dy * dy; distance < best_distance) {
      best_distance = distance;
      best = Place{at.map, at.x, at.y};
    }
  }
  return best;
}

std::optional<Place> saved(const Registry& registry, Entity entity, const Component::Position& pos) {
  const auto* point = registry.try_get<Component::RevivePoint>(entity);
  if (!point) return std::nullopt;
  const auto& data = *registry.ctx<std::shared_ptr<const GameData>>();
  const auto planet = data.planet(pos.spawn);
  if (!planet || planet != data.planet(pos.map)) return std::nullopt;
  return Place{pos.spawn, point->x, point->y};
}

float scattered(float at, const Roll& roll) {
  // RANDOM(1001) - 500
  return at + static_cast<float>(roll(2 * revive_scatter + 1) - 1 - revive_scatter);
}
}  // namespace

Place revive_place(const Registry& registry, Entity entity, CliReviveReq::ReviveRequest type, const Roll& roll) {
  const auto& pos = registry.get<Component::Position>(entity);
  std::optional<Place> place;
  switch (type) {
    case CliReviveReq::SAVE_POSITION:
      place = saved(registry, entity, pos);
      if (place) break;
      [[fallthrough]];
    case CliReviveReq::REVIVE_POSITION:
      place = nearest(registry, Spawn::RESPAWN_POINT, pos);
      if (!place) place = nearest(registry, Spawn::START_POINT, pos);
      break;
    case CliReviveReq::START_POSITION:
      place = nearest(registry, Spawn::START_POINT, pos);
      if (!place) place = nearest(registry, Spawn::RESPAWN_POINT, pos);
      break;
    default:
      break;
  }
  if (!place) return {pos.map, pos.x, pos.y};
  const float x = scattered(place->x, roll);
  return {place->map, x, scattered(place->y, roll)};
}

Place login_place(const Registry& registry, Entity entity, const Roll& roll) {
  // The characters table's default x and y: a row never given a place.
  constexpr float never_placed = 520000;
  const auto& pos = registry.get<Component::Position>(entity);
  if (pos.x == never_placed && pos.y == never_placed) {
    return revive_place(registry, entity, CliReviveReq::START_POSITION, roll);
  }
  return {pos.map, pos.x, pos.y};
}

void revive(EntitySystem& entitySystem, Entity entity, const CliReviveReq& packet) {
  auto& registry = entitySystem.registry();
  if (!registry.all_of<Component::Life, Component::Position>(entity)) return;
  auto& life = registry.get<Component::Life>(entity);
  const bool dead = life.hp <= 0;
  auto type = packet.get_reviveType();
  // The dead pick from the death dialog's buttons; reviving where one fell
  // has none. The living are answered where they stand: the original sent
  // them to a revive point for free.
  if (dead && type != CliReviveReq::REVIVE_POSITION && type != CliReviveReq::SAVE_POSITION &&
      type != CliReviveReq::START_POSITION) {
    return;
  }
  if (!dead) type = CliReviveReq::CURRENT_POSITION;
  const auto place = revive_place(registry, entity, type, dice());
  const int32_t revived = revive_hp_percent * life.maxHp / 100;
  // No free healing for the living.
  life.hp = dead ? revived : std::min(revived, life.hp);
  // The dead revived on a PvP zone's map are not hurt for a while. Another
  // map loads the character afresh: it is told to protect it there.
  const auto& pvp = registry.ctx<std::shared_ptr<const GameData>>()->pvp;
  const auto zone = pvp.find(place.map);
  if (dead && zone != pvp.end() && zone->second != 0) {
    if (place.map == registry.get<Component::Position>(entity).map) {
      Control::protect_revived(registry, entity, std::chrono::steady_clock::now());
    } else {
      const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(Control::revive_protection).count();
      registry.ctx<Outbox>().send_to_map(
          place.map, RoseCommon::Packet::IscReviveProtection::create(registry.get<Component::BasicInfo>(entity).charId,
                                                                     static_cast<uint32_t>(ms)));
    }
  }
  entitySystem.teleport_entity(entity, place.x, place.y, place.map);
}

namespace {
// Characters revived onto this map from another, by character id: until
// when they are protected.
struct Arriving {
  std::map<uint32_t, Clock::time_point> until;
};
}  // namespace

void revived_elsewhere(EntitySystem& entitySystem, Entity from, const RoseCommon::Packet::IscReviveProtection& packet) {
  if (from != entt::null) return;
  auto& until = entitySystem.registry().ctx_or_set<Arriving>().until;
  const auto now = Clock::now();
  // Those who never came are forgotten.
  std::erase_if(until, [now](const auto& entry) { return entry.second <= now; });
  until[packet.get_charId()] = now + std::chrono::milliseconds(packet.get_ms());
}

void arrived(Registry& registry, Entity entity) {
  auto* arriving = registry.try_ctx<Arriving>();
  const auto* info = registry.try_get<Component::BasicInfo>(entity);
  if (!arriving || !info) return;
  const auto it = arriving->until.find(info->charId);
  if (it == arriving->until.end()) return;
  const auto until = it->second;
  arriving->until.erase(it);
  if (until > Clock::now()) Control::protect_revived(registry, entity, until - Control::revive_protection);
}

void set_revive_point(EntitySystem& entitySystem, Entity entity, const RoseCommon::Packet::CliReviveSetPos&) {
  auto& registry = entitySystem.registry();
  auto* pos = registry.try_get<Component::Position>(entity);
  if (!pos) return;
  const auto point = nearest(registry, Spawn::RESPAWN_POINT, *pos);
  if (!point) return;
  pos->spawn = point->map;
  registry.emplace_or_replace<Component::RevivePoint>(entity, point->x, point->y);
}

}  // namespace Battle
