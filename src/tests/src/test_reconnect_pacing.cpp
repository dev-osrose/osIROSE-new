#include "gtest/gtest.h"

#include "reconnect_pacing.h"

using namespace std::chrono_literals;
using RoseCommon::ReconnectPacing;

// The map server reconnected to char about 40 times a second while char
// refused its ISC password; the wait now grows instead.
TEST(ReconnectPacing, GrowsWhileLinksDropAtOnce) {
  ReconnectPacing pacing;
  auto now = ReconnectPacing::Clock::time_point{} + 1h;
  std::vector<long> waits;
  for (int i = 0; i < 7; ++i) {
    pacing.connected(now);
    now += 100ms;  // refused right away
    const auto wait = pacing.next(now);
    waits.push_back(wait.count());
    now += wait;
  }
  EXPECT_EQ((std::vector<long>{1, 2, 4, 8, 16, 30, 30}), waits);
}

TEST(ReconnectPacing, StartsOverAfterALinkThatHeld) {
  ReconnectPacing pacing;
  auto now = ReconnectPacing::Clock::time_point{} + 1h;
  for (int i = 0; i < 4; ++i) {
    pacing.connected(now);
    now += 1s;
    now += pacing.next(now);
  }
  pacing.connected(now);
  now += 2min;
  EXPECT_EQ(1s, pacing.next(now));
}

// Reconnects that fail never connect: the wait stays long however old the
// last good link is.
TEST(ReconnectPacing, StaysLongWhileReconnectsFail) {
  ReconnectPacing pacing;
  auto now = ReconnectPacing::Clock::time_point{} + 1h;
  pacing.connected(now);
  now += 10min;  // a link that held, then dropped
  std::vector<long> waits;
  for (int i = 0; i < 8; ++i) {
    const auto wait = pacing.next(now);
    waits.push_back(wait.count());
    now += wait;  // and the reconnect fails
  }
  EXPECT_EQ((std::vector<long>{1, 2, 4, 8, 16, 30, 30, 30}), waits);
}
