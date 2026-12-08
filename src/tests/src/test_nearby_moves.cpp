#include "gtest/gtest.h"

#include "kit/test_kit.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <vector>

// Map 20, where new characters start, holds about 1,100 monsters, most of
// them wandering. Each one's step every 50 ms must not cost a walk over
// everything in view while it stays inside its 10 m cell.

namespace {
constexpr float origin = 520000;  // a cell corner (10 m cells)
constexpr int cells = 10;     // 10 x 10 cells of 10 m: all in view of each other
constexpr int per_cell = 11;  // 1,100 in all

std::vector<Entity> crowd(EntitySystem& es) {
  std::vector<Entity> all;
  for (int i = 0; i < cells * cells * per_cell; ++i) {
    const int cell = i / per_cell, k = i % per_cell;
    // 1 to 7 m into its cell: a 1 m step east stays inside.
    const float x = origin + 1000 * (cell % cells) + 100 + 60 * k, y = origin + 1000 * (cell / cells) + 500;
    const auto e = TestKit::character(es, static_cast<uint16_t>(i + 1), x, y);
    es.update_position(e, x, y);  // into the view grid
    all.push_back(e);
  }
  return all;
}

bool sees(EntitySystem& es, Entity who, Entity what) {
  const auto near = es.get_nearby(who);
  return std::find(near.begin(), near.end(), what) != near.end();
}
}  // namespace

TEST(NearbyMoves, ACrowdSteppingInsideItsCellsTakesLessThanOneTick) {
  const auto es = TestKit::entity_system();
  const auto all = crowd(*es);
  const auto start = std::chrono::steady_clock::now();
  for (const auto e : all) {
    const auto& pos = es->get_component<Component::Position>(e);
    es->update_position(e, pos.x + 100, pos.y);
  }
  const auto took = std::chrono::steady_clock::now() - start;
  EXPECT_LT(took, std::chrono::milliseconds(50));
}

TEST(NearbyMoves, AStepIntoAnotherCellStillChangesWhoIsInView) {
  const auto es = TestKit::entity_system();
  const auto walker = TestKit::character(*es, 1, origin + 100, origin + 100);
  const auto other = TestKit::character(*es, 2, origin + 100 + 20000, origin + 100);  // 200 m east
  es->update_position(walker, origin + 100, origin + 100);
  es->update_position(other, origin + 100 + 20000, origin + 100);
  ASSERT_FALSE(sees(*es, walker, other));
  es->update_position(walker, origin + 100 + 15000, origin + 100);  // 150 m on: 50 m off
  EXPECT_TRUE(sees(*es, walker, other));
  EXPECT_TRUE(sees(*es, other, walker));
}

TEST(NearbyMoves, AStepInsideTheCellKeepsTheViewAsItWas) {
  const auto es = TestKit::entity_system();
  const auto walker = TestKit::character(*es, 1, origin + 100, origin + 100);
  const auto other = TestKit::character(*es, 2, origin + 5100, origin + 100);
  es->update_position(walker, origin + 100, origin + 100);
  es->update_position(other, origin + 5100, origin + 100);
  es->update_position(walker, origin + 900, origin + 900);
  EXPECT_TRUE(sees(*es, walker, other));
  EXPECT_TRUE(sees(*es, other, walker));
}

// Who is in view goes both ways: the grid walk took 10 cells one way and 9
// the other, so at 100 m one player saw the other but not back, and a step
// across that edge announced someone already shown.
TEST(NearbyMoves, TheViewIsMutualAtItsEdge) {
  const auto es = TestKit::entity_system();
  const auto a = TestKit::character(*es, 1, origin + 500, origin + 500);
  const auto b = TestKit::character(*es, 2, origin + 500, origin + 500);
  es->update_position(a, origin + 500, origin + 500);
  for (int dx = -12; dx <= 12; ++dx) {
    es->update_position(b, origin + 500 + 1000.f * static_cast<float>(dx), origin + 500);
    EXPECT_EQ(sees(*es, a, b), sees(*es, b, a)) << dx << " cells";
    EXPECT_EQ(std::abs(dx) <= 10, sees(*es, a, b)) << dx << " cells";
  }
}
