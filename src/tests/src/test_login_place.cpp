#include "gtest/gtest.h"

#include "combat/revive.h"
#include "components/position.h"
#include "kit/test_kit.h"

// Where a login puts a character: where it was saved, as
// the original (m_PosSTART from the character's row). Every login used to
// put it at its map's start, which also lost the Start Point a new
// character picked. One never placed (the table's default spot)
// still starts at its map's start.

using Spawn = Component::PlayerSpawn;

namespace {
const Battle::Roll centre = [](int32_t) { return 501; };  // no scatter

struct World {
  std::unique_ptr<EntitySystem> es = TestKit::entity_system();
  World() { es->create_player_spawn(Spawn::START_POINT, 1, 5150, 5150); }
  Battle::Place login(float x, float y) {
    const auto me = TestKit::character(*es, 1, x, y);
    return Battle::login_place(es->registry(), me, centre);
  }
};
}  // namespace

TEST(LoginPlace, WhereItWasSaved) {
  World w;
  const auto place = w.login(568700, 520222);
  EXPECT_EQ(1, place.map);
  EXPECT_FLOAT_EQ(568700, place.x);
  EXPECT_FLOAT_EQ(520222, place.y);
}

TEST(LoginPlace, NeverPlacedItStartsAtItsMapsStart) {
  World w;
  const auto place = w.login(520000, 520000);
  EXPECT_FLOAT_EQ(515000, place.x);
  EXPECT_FLOAT_EQ(515000, place.y);
}
