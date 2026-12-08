#include "gtest/gtest.h"

#include "cli_revive_req.h"
#include "cli_revive_set_pos.h"
#include "combat/revive.h"
#include "components/life.h"
#include "components/magic.h"
#include "components/position.h"
#include "components/revive_point.h"
#include "kit/test_kit.h"

// Getting up again (Recv_cli_REVIVE_REQ in the original server): at the
// nearest revive point of the map, the saved place when it is on the same
// planet, or the map's start, each scattered up to 5 m; with 30 % of full
// health. PAKCS_REVIVE_SET_POS saves the place (Recv_cli_SET_REVIVE_POS).

using Request = RoseCommon::Packet::CliReviveReq;
using Spawn = Component::PlayerSpawn;

namespace {
// The middle of the scatter: RANDOM(1001) gives 500.
const Battle::Roll centre = [](int32_t) { return 501; };

std::shared_ptr<const GameData> planets() {
  auto data = std::make_shared<GameData>();
  data->planets = {{1, 1}, {2, 1}, {51, 2}};
  return data;
}

struct World {
  std::unique_ptr<EntitySystem> es = TestKit::entity_system(planets());
  Registry& registry = es->registry();
  Entity me = TestKit::character(*es, 1, 520000, 520000);

  World() {
    // Points are given in metres, as the spawn scripts do.
    es->create_player_spawn(Spawn::RESPAWN_POINT, 1, 5300, 5200);
    es->create_player_spawn(Spawn::RESPAWN_POINT, 1, 5100, 5200);
    es->create_player_spawn(Spawn::START_POINT, 1, 5150, 5150);
  }

  Battle::Place place(Request::ReviveRequest type) { return Battle::revive_place(registry, me, type, centre); }

  void save_revive(uint16_t map, float x, float y) {
    registry.get<Component::Position>(me).spawn = map;
    registry.emplace_or_replace<Component::RevivePoint>(me, x, y);
  }
};

void expect_at(const Battle::Place& place, uint16_t map, float x, float y) {
  EXPECT_EQ(map, place.map);
  EXPECT_FLOAT_EQ(x, place.x);
  EXPECT_FLOAT_EQ(y, place.y);
}
}  // namespace

TEST(Revive, AtTheNearestRevivePointOfTheMap) {
  World w;
  expect_at(w.place(Request::REVIVE_POSITION), 1, 510000, 520000);
}

TEST(Revive, AtTheStartOfTheMap) {
  World w;
  expect_at(w.place(Request::START_POSITION), 1, 515000, 515000);
}

TEST(Revive, TheScatterIsUpToFiveMetresEachWay) {
  World w;
  const Battle::Roll low = [](int32_t n) {
    EXPECT_EQ(1001, n);
    return 1;
  };
  const auto place = Battle::revive_place(w.registry, w.me, Request::REVIVE_POSITION, low);
  EXPECT_FLOAT_EQ(509500, place.x);
  EXPECT_FLOAT_EQ(519500, place.y);
}

TEST(Revive, AtTheSavedPlaceOnTheSamePlanet) {
  World w;
  w.save_revive(2, 555000, 556000);
  expect_at(w.place(Request::SAVE_POSITION), 2, 555000, 556000);
}

TEST(Revive, NotAtASavedPlaceOnAnotherPlanetOrNoneSaved) {
  World w;
  expect_at(w.place(Request::SAVE_POSITION), 1, 510000, 520000);
  w.save_revive(51, 555000, 556000);
  expect_at(w.place(Request::SAVE_POSITION), 1, 510000, 520000);
}

TEST(Revive, WithoutPointsWhereTheCharacterIs) {
  auto es = TestKit::entity_system();
  const auto me = TestKit::character(*es, 1, 523456, 524567);
  const auto place = Battle::revive_place(es->registry(), me, Request::REVIVE_POSITION, centre);
  expect_at(place, 1, 523456, 524567);
}

TEST(Revive, SavingTakesTheNearestRevivePointHere) {
  World w;
  w.registry.get<Component::Position>(w.me).spawn = 2;
  Battle::set_revive_point(*w.es, w.me, RoseCommon::Packet::CliReviveSetPos::create());
  EXPECT_EQ(1, w.registry.get<Component::Position>(w.me).spawn);
  const auto& saved = w.registry.get<Component::RevivePoint>(w.me);
  EXPECT_FLOAT_EQ(510000, saved.x);
  EXPECT_FLOAT_EQ(520000, saved.y);
}

TEST(Revive, TheDeadGetUpWithThirtyPercentHealthAtTheirPick) {
  World w;
  auto& life = w.registry.get<Component::Life>(w.me);
  life.hp = 0;
  life.maxHp = 1000;
  Battle::revive(*w.es, w.me, Request::create(Request::REVIVE_POSITION));
  EXPECT_EQ(300, life.hp);
  const auto& pos = w.registry.get<Component::Position>(w.me);
  EXPECT_NEAR(510000, pos.x, 500);
  EXPECT_NEAR(520000, pos.y, 500);
}

TEST(Revive, TheLivingStayWhereTheyAreWithAtMostThirtyPercent) {
  World w;
  auto& life = w.registry.get<Component::Life>(w.me);
  life.maxHp = 1000;
  life.hp = 900;
  Battle::revive(*w.es, w.me, Request::create(Request::REVIVE_POSITION));
  EXPECT_EQ(300, life.hp);
  life.hp = 100;
  Battle::revive(*w.es, w.me, Request::create(Request::REVIVE_POSITION));
  EXPECT_EQ(100, life.hp);
  const auto& pos = w.registry.get<Component::Position>(w.me);
  EXPECT_FLOAT_EQ(520000, pos.x);
  EXPECT_FLOAT_EQ(520000, pos.y);
}
