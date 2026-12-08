#include "gtest/gtest.h"

#include "session_refresh.h"

#include <chrono>

// When a map client refreshes its session (on PAKCS_ALIVE): at once, then at
// most every 2 minutes, each client on its own clock.

namespace {
using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;
const Clock::time_point start{1h};
}  // namespace

TEST(SessionRefresh, TheFirstAliveRefreshes) {
  Core::SessionRefresh refresh;
  EXPECT_TRUE(refresh.due(start));
}

TEST(SessionRefresh, NotAgainWithinTwoMinutes) {
  Core::SessionRefresh refresh;
  ASSERT_TRUE(refresh.due(start));
  EXPECT_FALSE(refresh.due(start + 1min));
  EXPECT_FALSE(refresh.due(start + 119s));
}

TEST(SessionRefresh, AgainAfterTwoMinutes) {
  Core::SessionRefresh refresh;
  ASSERT_TRUE(refresh.due(start));
  EXPECT_TRUE(refresh.due(start + 2min));
  EXPECT_FALSE(refresh.due(start + 3min));
  EXPECT_TRUE(refresh.due(start + 4min + 30s));
}

TEST(SessionRefresh, EachClientHasItsOwnClock) {
  // One shared clock let only one client in 2 minutes keep its session.
  Core::SessionRefresh first;
  Core::SessionRefresh second;
  ASSERT_TRUE(first.due(start));
  EXPECT_TRUE(second.due(start + 1s));
}
