#include "gtest/gtest.h"

#include "limits/admission.h"
#include "limits/bucket.h"
#include "limits/flood_watch.h"
#include "limits/players.h"

// The node's limits on its own: rates, the flood watch, connections by
// address and the player cap.

using namespace Node;
using namespace std::chrono_literals;

namespace {
const Clock::time_point start{};
}

TEST(NodeLimits, ABucketTakesItsBurstThenItsRate) {
  const Rate rate{200, 100};
  auto bucket = full(rate, start);
  for (int i = 0; i < 200; ++i) ASSERT_TRUE(take(bucket, rate, start)) << i;
  EXPECT_FALSE(take(bucket, rate, start));
  EXPECT_FALSE(take(bucket, rate, start + 5ms));
  EXPECT_TRUE(take(bucket, rate, start + 10ms));
  EXPECT_FALSE(take(bucket, rate, start + 10ms));
}

TEST(NodeLimits, AReservationPastTheBurstWaitsItsTurn) {
  const Rate rate{5, 1};
  auto bucket = full(rate, start);
  for (int i = 0; i < 5; ++i) ASSERT_EQ(Clock::duration::zero(), reserve(bucket, rate, start)) << i;
  EXPECT_EQ(Clock::duration(1s), reserve(bucket, rate, start));
  EXPECT_EQ(Clock::duration(2s), reserve(bucket, rate, start));
  // Refilled in the meantime: the queue moved up by a token a second.
  EXPECT_EQ(Clock::duration(2s), reserve(bucket, rate, start + 1s));
}

TEST(NodeLimits, AFloodIsMostOfHalfAMinuteHeld) {
  FloodWatch watch;
  for (int64_t second = 0; second < 19; ++second) held(watch, second);
  EXPECT_FALSE(due(watch, 19, 20, 30));
  held(watch, 19);
  EXPECT_FALSE(due(watch, 19, 20, 30));  // the 20th second is not over yet
  EXPECT_TRUE(due(watch, 20, 20, 30));
}

TEST(NodeLimits, HeldSecondsOutOfTheWindowDoNotCount) {
  FloodWatch watch;
  for (int64_t second = 0; second < 20; ++second) held(watch, second);
  EXPECT_TRUE(due(watch, 20, 20, 30));
  EXPECT_TRUE(due(watch, 30, 20, 30));
  EXPECT_FALSE(due(watch, 31, 20, 30));
  EXPECT_FALSE(due(watch, 1000, 20, 30));
}

TEST(NodeLimits, ConnectionsByAddressAndInAll) {
  Admission admission;
  EXPECT_TRUE(admit(admission, "10.0.0.1", 3, 2));
  EXPECT_TRUE(admit(admission, "10.0.0.1", 3, 2));
  EXPECT_FALSE(admit(admission, "10.0.0.1", 3, 2));
  EXPECT_TRUE(admit(admission, "10.0.0.2", 3, 2));
  EXPECT_FALSE(admit(admission, "10.0.0.3", 3, 2));  // three in all
  release(admission, "10.0.0.1");
  EXPECT_TRUE(admit(admission, "10.0.0.1", 3, 2));
}

TEST(NodeLimits, NoLimitIsZero) {
  Admission admission;
  for (int i = 0; i < 100; ++i) ASSERT_TRUE(admit(admission, "10.0.0.1", 0, 0));
}

TEST(NodeLimits, APlayersPlaceOutlivesItsConnectionsForTheGrace) {
  Players players;
  hold(players, 1);
  hold(players, 2);
  EXPECT_FALSE(room(players, 2, start, 30s));
  EXPECT_TRUE(room(players, 3, start, 30s));
  EXPECT_TRUE(room(players, 0, start, 30s));  // no cap

  hold(players, 1);  // the same player's second link
  leave(players, 1, start);
  EXPECT_FALSE(room(players, 2, start + 40s, 30s));  // one link still open
  leave(players, 1, start + 40s);
  EXPECT_FALSE(room(players, 2, start + 69s, 30s));
  EXPECT_TRUE(room(players, 2, start + 71s, 30s));
}
