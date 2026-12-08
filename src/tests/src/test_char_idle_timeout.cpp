#include "gtest/gtest.h"

#include "ccharclient.h"

// Which clients the servers close after 5 idle minutes. In the world the game
// client sends nothing on its world (char) connection: its PAKCS_ALIVE goes to
// the zone socket only. Closing that connection deleted the account's sessions
// and the next map change failed, so the char server only times out clients
// that have not logged in yet (the original world server never closed a quiet
// in-game client either).

namespace {
struct Probe : CCharClient {
  using State = CCharClient::eSTATE;  // not `using CCharClient::eSTATE`: MSVC still checks the base's access
  using CCharClient::idle_timeout_in;
};
}  // namespace

TEST(CharIdleTimeout, AClientThatHasNotLoggedInTimesOut) {
  EXPECT_TRUE(Probe::idle_timeout_in(Probe::State::DEFAULT));
}

TEST(CharIdleTimeout, ALoggedInWorldConnectionDoesNot) {
  EXPECT_FALSE(Probe::idle_timeout_in(Probe::State::LOGGEDIN));
}

TEST(CharIdleTimeout, NorOneBeingTransferred) {
  EXPECT_FALSE(Probe::idle_timeout_in(Probe::State::TRANSFERING));
}

TEST(CharIdleTimeout, OtherClientsKeepTheTimeout) {
  const RoseCommon::CRoseClient client;
  EXPECT_TRUE(client.idle_timeout_applies());
}
