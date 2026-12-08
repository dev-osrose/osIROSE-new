#include "gtest/gtest.h"

#include "components/inventory.h"
#include "components/life.h"
#include "components/mob.h"
#include "components/position.h"
#include "components/spawner.h"
#include "kit/gm_kit.h"
#include "srv_damage.h"

// /mon, /killall, /regen, /tp, /pos, /item and /zuly.

using GmKit::say;

namespace {
Entity mob(EntitySystem& es, uint16_t id, float x, float y, uint16_t map = 1) {
  auto& registry = es.registry();
  const auto entity = registry.create();
  Component::BasicInfo info{};
  info.id = id;
  registry.emplace<Component::BasicInfo>(entity, info);
  registry.emplace<Component::Mob>(entity);
  registry.emplace<Component::Life>(entity, 50, 50);
  registry.emplace<Component::Position>(entity, x, y, uint16_t{0}, uint16_t{0}, map);
  return entity;
}
}  // namespace

TEST(GmWorld, MonRefusesAnUnknownMonsterAndBadCounts) {
  auto es = TestKit::entity_system();
  const auto me = GmKit::character(*es, 1, GmKit::gm);
  EXPECT_EQ("No monster 99", say(*es, me, "/mon 99"));
  EXPECT_EQ(GmKit::wrong("Missing arguments: got 0, needs at least 1", "/mon"), say(*es, me, "/mon"));
  EXPECT_EQ(GmKit::wrong("'many' is not a valid count: a whole number; at most 50 spawn", "/mon"), say(*es, me, "/mon 1 many"));
}

TEST(GmWorld, KillallKillsTheMonstersInReachByNoOne) {
  auto es = TestKit::entity_system();
  auto& registry = es->registry();
  const auto me = GmKit::character(*es, 1, GmKit::gm);
  const auto near = mob(*es, 500, 521000, 520000);   // 10 m
  const auto far = mob(*es, 501, 540000, 520000);    // 200 m
  const auto dead = mob(*es, 502, 520500, 520000);
  registry.get<Component::Life>(dead).hp = 0;
  EXPECT_EQ("1 monster killed within 50 m", say(*es, me, "/killall 50"));
  EXPECT_EQ(0, registry.get<Component::Life>(near).hp);
  EXPECT_EQ(50, registry.get<Component::Life>(far).hp);
  const auto deaths = GmKit::sent<RoseCommon::Packet::SrvDamage>(*es);
  ASSERT_EQ(1u, deaths.size());
  EXPECT_EQ(0, deaths[0].second->get_attackerId());
  EXPECT_EQ(500, deaths[0].second->get_defenderId());
  mob(*es, 503, 521000, 520000, 2);  // another map
  EXPECT_EQ("1 monster killed within 1000 m", say(*es, me, "/killall 1000"));
  EXPECT_EQ(0, registry.get<Component::Life>(far).hp);
  EXPECT_EQ(GmKit::wrong("'1001' is not a valid distance: metres, more than 0 up to 1000", "/killall"),
            say(*es, me, "/killall 1001"));
}

TEST(GmWorld, RegenStopsAndStartsTheMapsSpawnPoints) {
  auto es = TestKit::entity_system();
  auto& registry = es->registry();
  const auto me = GmKit::character(*es, 1, GmKit::admin);
  const auto spawner = registry.create();
  registry.emplace<Component::Spawner>(spawner);
  EXPECT_EQ("Spawn points on map 1: off", say(*es, me, "/regen off"));
  EXPECT_TRUE(registry.all_of<Component::RegenOff>(spawner));
  EXPECT_EQ("Spawn points on map 1: already off", say(*es, me, "/regen off"));
  EXPECT_EQ("Spawn points on map 1: on", say(*es, me, "/regen on"));
  EXPECT_FALSE(registry.all_of<Component::RegenOff>(spawner));
}

TEST(GmWorld, TpMovesTheGmOrAPlayerOnTheMapInMetres) {
  auto es = TestKit::entity_system();
  auto& registry = es->registry();
  const auto me = GmKit::character(*es, 1, GmKit::gm);
  const auto other = GmKit::character(*es, 2, GmKit::player);
  EXPECT_EQ("Teleported to map 1 (5100 m, 5200 m)", say(*es, me, "/tp 1 5100 5200"));
  EXPECT_FLOAT_EQ(510000, registry.get<Component::Position>(me).x);
  EXPECT_FLOAT_EQ(520000, registry.get<Component::Position>(me).y);
  EXPECT_EQ("Teleported to map 1 (5150 m, 5150 m)", say(*es, me, "/tp 1 5150 5150 2"));
  EXPECT_FLOAT_EQ(515000, registry.get<Component::Position>(other).x);
  EXPECT_EQ("No player 9 on this map", say(*es, me, "/tp 1 5150 5150 9"));
  GmKit::character(*es, 3, GmKit::admin);
  EXPECT_EQ("Player3 is above your level", say(*es, me, "/tp 1 5150 5150 3"));
  EXPECT_EQ(GmKit::wrong("'0' is not a valid map: a map number, 1 or more", "/tp"), say(*es, me, "/tp 0 1 1"));
}

TEST(GmWorld, TpRefusesAMapTheDataDoesNotHave) {
  auto data = std::make_shared<GameData>();
  data->planets = {{1, 1}};
  auto es = TestKit::entity_system(data);
  const auto me = GmKit::character(*es, 1, GmKit::gm);
  EXPECT_EQ("No map 7", say(*es, me, "/tp 7 5100 5200"));
}

TEST(GmWorld, PosSaysWhereInUnitsAndMetres) {
  auto es = TestKit::entity_system();
  const auto me = GmKit::character(*es, 1, 100, 523456, 520000);
  EXPECT_EQ("Map 1 at (523456, 520000), (5234.56 m, 5200 m)", say(*es, me, "/pos"));
}

TEST(GmWorld, ZulyAddsAndTakesButNeverBelowNothing) {
  auto es = TestKit::entity_system();
  auto& registry = es->registry();
  const auto me = GmKit::character(*es, 1, GmKit::gm);
  EXPECT_EQ("Zuly: 1500", say(*es, me, "/zuly 500"));
  EXPECT_EQ(1500, registry.get<Component::Inventory>(me).zuly);
  EXPECT_EQ("Not that much zuly to take", say(*es, me, "/zuly -2000"));
  EXPECT_EQ(1500, registry.get<Component::Inventory>(me).zuly);
  EXPECT_EQ(GmKit::wrong("'lots' is not a valid amount: a whole number, negative to take", "/zuly"),
            say(*es, me, "/zuly lots"));
}

TEST(GmWorld, ItemRefusesWhatTheDataDoesNotHave) {
  auto es = TestKit::entity_system();
  const auto me = GmKit::character(*es, 1, GmKit::gm);
  EXPECT_EQ("No item 5 of type 3", say(*es, me, "/item 5 3"));
  EXPECT_EQ(GmKit::wrong("Missing arguments: got 1, needs at least 2", "/item"), say(*es, me, "/item 5"));
}
