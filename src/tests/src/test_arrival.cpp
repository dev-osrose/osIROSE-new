#include "gtest/gtest.h"

#include "kit/test_kit.h"
#include "components/computed_values.h"
#include "components/destination.h"
#include "components/position.h"

#include <chrono>

// The public-client run on 2026-12-07: a 4 m click put the player 360 m
// off, at another walker's destination. Arriving, the walk dropped its
// Destination and then read it: the pool had moved another's into its
// place. Its neighbors' clients were told it left, the NPCs around it were
// taken from its own client (an NPC talk closed), and later brought back.

namespace {
using namespace std::chrono_literals;

Entity walker(EntitySystem& es, uint16_t id, float x, float y, float to_x, float to_y) {
  const auto e = TestKit::character(es, id, x, y);
  es.update_position(e, x, y);
  es.registry().get<Component::ComputedValues>(e).runSpeed = 425;
  auto& dest = es.registry().emplace<Component::Destination>(e);
  dest.x = to_x;
  dest.y = to_y;
  dest.dist = std::hypot(to_x - x, to_y - y);
  return e;
}

const Component::Position& at(EntitySystem& es, Entity e) { return es.get_component<Component::Position>(e); }
}  // namespace

TEST(Arrival, AWalkerArrivesAtItsOwnDestination) {
  const auto es = TestKit::entity_system();
  const auto near = walker(*es, 1, 520000, 520000, 520000, 519600);   // 4 m south
  const auto far = walker(*es, 2, 530000, 530000, 542800, 542000);    // 180 m off
  es->move_walkers(1000ms);
  EXPECT_FLOAT_EQ(520000, at(*es, near).x);
  EXPECT_FLOAT_EQ(519600, at(*es, near).y);
  EXPECT_FALSE(es->has_component<Component::Destination>(near));
  EXPECT_TRUE(es->has_component<Component::Destination>(far));
}

TEST(Arrival, ThoseStillOnTheWayGoOnAtTheirSpeed) {
  const auto es = TestKit::entity_system();
  walker(*es, 1, 520000, 520000, 520000, 519600);
  const auto far = walker(*es, 2, 530000, 530000, 540000, 530000);
  es->move_walkers(1000ms);
  EXPECT_NEAR(530425, at(*es, far).x, 1);
  EXPECT_FLOAT_EQ(530000, at(*es, far).y);
}

// The owner's run of 2026-12-07: 437 cm/s. The server's walk went a tick
// behind its speed (the step was worked out from the last tick's distance,
// in whole milliseconds), so it reached a target it was told to walk to
// after the client did: 0.25 s late over 42 m.
namespace {
constexpr auto tick = 50ms;

int ticks_to_arrive(EntitySystem& es, Entity e) {
  int ticks = 0;
  while (es.has_component<Component::Destination>(e) && ticks < 10000) {
    es.move_walkers(tick);
    ++ticks;
  }
  return ticks;
}
}  // namespace

TEST(Arrival, AWalkGoesItsSpeedEachSecond) {
  const auto es = TestKit::entity_system();
  const auto e = walker(*es, 1, 520000, 520000, 525000, 520000);
  es->registry().get<Component::ComputedValues>(e).runSpeed = 437;
  for (int i = 0; i < 20; ++i) es->move_walkers(tick);
  EXPECT_NEAR(520437, at(*es, e).x, 0.5);
}

TEST(Arrival, AWalkArrivesWhenItsSpeedSaysSo) {
  // 4166 cm at 437 cm/s is 9.53 s: the 191st tick.
  const auto es = TestKit::entity_system();
  const auto e = walker(*es, 1, 520000, 520000, 524166, 520000);
  es->registry().get<Component::ComputedValues>(e).runSpeed = 437;
  EXPECT_EQ(191, ticks_to_arrive(*es, e));
  EXPECT_FLOAT_EQ(524166, at(*es, e).x);
}
