#pragma once

// What a test needs to run systems and handlers without MariaDB, Lua or a
// network: a small GameData, a registry with GameData and an outbox in its
// context, an EntitySystem, and a player entity.

#include "components/basic_info.h"
#include "components/character_graphics.h"
#include "components/client.h"
#include "components/computed_values.h"
#include "components/faction.h"
#include "components/guild.h"
#include "components/hotbar.h"
#include "components/quests.h"
#include "components/inventory.h"
#include "components/level.h"
#include "components/life.h"
#include "components/magic.h"
#include "components/position.h"
#include "components/skills.h"
#include "components/stamina.h"
#include "components/stats.h"
#include "components/status_effects.h"
#include "components/wishlist.h"
#include "teams.h"
#include "entity_system.h"
#include "game_data.h"
#include "outbox.h"

#include <memory>
#include <vector>

namespace TestKit {

inline std::shared_ptr<const GameData> game_data(const std::vector<RoseCommon::ItemDef>& items = {}) {
  auto data = std::make_shared<GameData>();
  for (const auto& item : items) data->items[{static_cast<uint8_t>(item.type), item.id}] = item;
  return data;
}

// What systems run on: the context EntitySystem gives its registry.
inline Registry registry(std::shared_ptr<const GameData> data = game_data()) {
  Registry registry;
  registry.set<std::shared_ptr<const GameData>>(std::move(data));
  registry.set<Outbox>();
  return registry;
}

// For handlers, which take the EntitySystem.
inline std::unique_ptr<EntitySystem> entity_system(std::shared_ptr<const GameData> data = game_data()) {
  return std::make_unique<EntitySystem>(1, nullptr, std::move(data), "");
}

inline Entity player(Registry& registry, uint16_t id = 1) {
  const auto entity = registry.create();
  auto& info = registry.emplace<Component::BasicInfo>(entity);
  info.name = "Player" + std::to_string(id);
  info.id = id;
  return entity;
}

// A loaded character, with the components load_character gives one (and no
// client to send to), at (x, y) on map 1.
inline Entity character(EntitySystem& es, uint16_t id, float x = 520000, float y = 520000) {
  using namespace Component;
  auto& registry = es.registry();
  const auto entity = registry.create();
  BasicInfo info{};
  info.name = "Player" + std::to_string(id);
  info.id = id;
  info.charId = id;
  info.teamId = Teams::player;
  info.statPoints = 10;
  registry.emplace<BasicInfo>(entity, info);  // filled first: the id is registered on construction
  registry.emplace<Client>(entity);
  registry.emplace<ComputedValues>(entity);
  registry.emplace<Faction>(entity);
  registry.emplace<CharacterGraphics>(entity);
  registry.emplace<Guild>(entity);
  registry.emplace<Hotbar>(entity);
  registry.emplace<Quests>(entity);
  registry.emplace<Wishlist>(entity);
  registry.emplace<Inventory>(entity).zuly = 1000;
  registry.emplace<Level>(entity).level = 10;
  auto& life = registry.emplace<Life>(entity);
  life.hp = life.maxHp = 100;
  auto& magic = registry.emplace<Magic>(entity);
  magic.mp = magic.maxMp = 50;
  registry.emplace<Position>(entity, x, y, uint16_t{0}, uint16_t{1}, uint16_t{1});
  registry.emplace<Skills>(entity);
  registry.emplace<Stamina>(entity);
  registry.emplace<Stats>(entity);
  registry.emplace<StatusEffects>(entity);
  return entity;
}

}  // namespace TestKit
