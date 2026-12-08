#pragma once

#include "gtest/gtest.h"

#include "components/basic_info.h"
#include "components/life.h"
#include "components/mob.h"
#include "components/position.h"
#include "items/loot.h"
#include "kit/ai_kit.h"
#include "kit/item_kit.h"
#include "kit/test_kit.h"
#include "outbox.h"
#include "srv_pickup_item_reply.h"
#include "teams.h"

#include <chrono>

// A map with a dead monster and two players by it, for its drops.
namespace LootKit {
using namespace ItemKit;
using namespace std::chrono_literals;
using RoseCommon::ItemType;
using RoseCommon::Packet::SrvPickupItemReply;
using PickupItemResult = SrvPickupItemReply::PickupItemResult;

inline const auto t0 = Items::Clock::time_point{} + 1h;
constexpr float x0 = 520000, y_0 = 520000;

inline RoseCommon::ItemDef material() {
  auto item = def(ItemType::ITEM_ETC, 0, 1);
  item.is_stackable = true;
  return item;
}

inline std::shared_ptr<const GameData> data() { return TestKit::game_data({material(), def(ItemType::ITEM_WEAPON_R, 211, 1)}); }

// Characters' ids are set by hand: above those the map hands out.
struct Field {
  std::unique_ptr<EntitySystem> es = TestKit::entity_system(data());
  Registry& registry = es->registry();
  Entity monster = make_monster();
  Entity me = TestKit::character(*es, 501, x0, y_0);
  Entity other = TestKit::character(*es, 502, x0, y_0);

  Entity make_monster() {
    const auto entity = registry.create();
    Component::BasicInfo info{};
    info.id = 100;
    info.teamId = Teams::monster;
    registry.emplace<Component::BasicInfo>(entity, info);
    registry.emplace<Component::Mob>(entity);
    registry.emplace<Component::Life>(entity, 0, 100);
    registry.emplace<Component::Position>(entity, x0, y_0, uint16_t{0}, uint16_t{1}, uint16_t{1});
    return entity;
  }

  Entity lay(const Items::Drop& drop, Entity owner) {
    return Items::lay_loot(*es, monster, owner, drop, t0, AiKit::fixed(101));
  }
  uint16_t id_of(Entity entity) { return registry.get<Component::BasicInfo>(entity).id; }

  std::vector<const SrvPickupItemReply*> replies() {
    std::vector<const SrvPickupItemReply*> found;
    for (const auto& m : registry.ctx<Outbox>().messages) {
      if (const auto* p = dynamic_cast<const SrvPickupItemReply*>(m.packet.get())) {
        EXPECT_EQ(Outbox::To::Entity, m.to);
        found.push_back(p);
      }
    }
    return found;
  }
  PickupItemResult pick(Entity who, Entity field, Items::Clock::time_point now = t0) {
    registry.ctx<Outbox>().messages.clear();
    Items::pickup(*es, who, id_of(field), now);
    const auto got = replies();
    EXPECT_EQ(1u, got.size());
    return got.empty() ? PickupItemResult::NO_ITEM : got[0]->get_result();
  }
};

inline const Items::Drop stones{static_cast<uint8_t>(ItemType::ITEM_ETC), 1, 3};
}  // namespace LootKit
