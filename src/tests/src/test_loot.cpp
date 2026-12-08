#include "gtest/gtest.h"

#include "components/field_item.h"
#include "components/life.h"
#include "components/mob.h"
#include "items/loot.h"
#include "kit/ai_kit.h"
#include "kit/item_kit.h"
#include "kit/loot_kit.h"
#include "srv_pickup_item_reply.h"
#include "teams.h"

// A kill's drop on the ground, who may pick it up, and when it goes.

using namespace ItemKit;
using namespace std::chrono_literals;
using RoseCommon::ItemType;
using RoseCommon::Packet::SrvPickupItemReply;
using PickupItemResult = SrvPickupItemReply::PickupItemResult;

using namespace LootKit;

TEST(Loot, TheFirstRecentHitterEarnsIt) {
  Field f;
  Items::record_hit(f.registry, f.monster, f.me, t0);
  Items::record_hit(f.registry, f.monster, f.other, t0 + 1s);
  Items::record_hit(f.registry, f.monster, f.other, t0 + 6s);
  EXPECT_EQ(f.me, Items::loot_owner(f.registry, f.monster, t0 + 6s));
  // Its last hit is too long ago now.
  EXPECT_EQ(f.other, Items::loot_owner(f.registry, f.monster, t0 + 11s));
  EXPECT_TRUE(Items::loot_owner(f.registry, f.monster, t0 + 17s) == entt::null);
  // Not one that died.
  Items::record_hit(f.registry, f.monster, f.me, t0 + 12s);
  f.registry.get<Component::Life>(f.me).hp = 0;
  EXPECT_EQ(f.other, Items::loot_owner(f.registry, f.monster, t0 + 12s));
}

TEST(Loot, LaidNearTheMonsterForTheKillPacket) {
  Field f;
  const auto field = f.lay(stones, f.me);
  ASSERT_FALSE(field == entt::null);
  const auto& at = f.registry.get<Component::Position>(field);
  EXPECT_NEAR(x0, at.x, 100.f);
  EXPECT_NEAR(y_0, at.y, 100.f);
  EXPECT_EQ(field, f.es->get_entity_from_id(f.id_of(field)));
  EXPECT_EQ(f.me, f.registry.get<Component::FieldItem>(field).owner);
  // Not shown by itself: the killing damage packet carries it.
  EXPECT_TRUE(f.registry.ctx<Outbox>().messages.empty());
  const auto shown = Items::dropped(*f.es, field);
  EXPECT_EQ(f.id_of(field), shown.get_id());
  EXPECT_EQ(501, shown.get_ownerId());
  EXPECT_EQ(static_cast<int>(ItemType::ITEM_ETC), shown.get_item().get_header().get_type());
}

TEST(Loot, OnlyTheOwnerForAMinute) {
  Field f;
  const auto field = f.lay(stones, f.me);
  EXPECT_EQ(PickupItemResult::NOT_OWNER, f.pick(f.other, field, t0 + 59s));
  EXPECT_EQ(PickupItemResult::OK, f.pick(f.other, field, t0 + 60s));
}

TEST(Loot, PickedUpIntoTheBag) {
  Field f;
  const auto field = f.lay(stones, f.me);
  const auto id = f.id_of(field);
  EXPECT_EQ(PickupItemResult::OK, f.pick(f.me, field));
  const auto reply = f.replies().at(0);
  EXPECT_EQ(72, reply->get_slot());  // the first slot of the materials page
  EXPECT_EQ(3u, reply->get_item().get_data().get_count());
  EXPECT_EQ(field, at(f.registry, f.me, 72));
  EXPECT_FALSE(f.registry.all_of<Component::Position>(field));
  EXPECT_TRUE(f.es->get_entity_from_id(id) == entt::null);  // its id given back
}

TEST(Loot, OntoAStackOfTheSame) {
  Field f;
  const auto held = put(f.registry, f.me, 75, material());
  f.registry.get<Component::Item>(held).count = 10;
  const auto field = f.lay(stones, f.me);
  EXPECT_EQ(PickupItemResult::OK, f.pick(f.me, field));
  EXPECT_EQ(75, f.replies().at(0)->get_slot());
  EXPECT_EQ(13u, f.registry.get<Component::Item>(held).count);
  EXPECT_FALSE(f.registry.valid(field));
}

TEST(Loot, MoneyGoesToTheZuly) {
  Field f;
  const auto field = f.lay({Items::money_type, 0, 72}, f.me);
  EXPECT_EQ(PickupItemResult::OK, f.pick(f.me, field));
  EXPECT_EQ(1072, f.registry.get<Component::Inventory>(f.me).zuly);
}

TEST(Loot, OutOfReachOrGoneIsNoItem) {
  Field f;
  const auto field = f.lay(stones, f.me);
  f.registry.get<Component::Position>(f.me).x += 500;
  EXPECT_EQ(PickupItemResult::NO_ITEM, f.pick(f.me, field));
  EXPECT_TRUE(f.registry.all_of<Component::Position>(field));
  f.registry.ctx<Outbox>().messages.clear();
  Items::pickup(*f.es, f.me, 999, t0);
  ASSERT_EQ(1u, f.replies().size());
  EXPECT_EQ(PickupItemResult::NO_ITEM, f.replies()[0]->get_result());
  // Not a field item: the player standing there.
  f.registry.ctx<Outbox>().messages.clear();
  Items::pickup(*f.es, f.me, 502, t0);
  EXPECT_EQ(PickupItemResult::NO_ITEM, f.replies().at(0)->get_result());
}

TEST(Loot, AFullBagLeavesItThere) {
  Field f;
  for (size_t slot = 72; slot < 102; ++slot) put(f.registry, f.me, slot, def(ItemType::ITEM_ETC, 0, 9));
  const auto field = f.lay(stones, f.me);
  EXPECT_EQ(PickupItemResult::INVENTORY_FULL, f.pick(f.me, field));
  EXPECT_TRUE(f.registry.all_of<Component::Position>(field));
}

TEST(Loot, GoneAfterNinetySeconds) {
  Field f;
  const auto field = f.lay(stones, f.me);
  Items::tidy_loot(*f.es, t0 + 89s);
  EXPECT_TRUE(f.registry.all_of<Component::Position>(field));
  Items::tidy_loot(*f.es, t0 + 90s);
  EXPECT_FALSE(f.registry.valid(field) && f.registry.all_of<Component::Position>(field));
}
