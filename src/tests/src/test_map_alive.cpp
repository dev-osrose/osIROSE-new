#include "gtest/gtest.h"

#include "cmapclient.h"

// Which map clients keep their session alive on PAKCS_ALIVE: a client in the
// world is ONMAP, and its session must not run out (the LoginServer drops
// sessions older than 5 minutes; the next map change then fails to join).

namespace {
struct Probe : CMapClient {
  using CMapClient::alive_keeps_session;
  using State = CMapClient::eSTATE;  // not `using CMapClient::eSTATE`: MSVC still checks the base's access
};
}  // namespace

TEST(MapAlive, AClientInTheWorldKeepsItsSession) {
  EXPECT_TRUE(Probe::alive_keeps_session(Probe::State::ONMAP));
}

TEST(MapAlive, AClientLoadingTheMapKeepsItsSession) {
  EXPECT_TRUE(Probe::alive_keeps_session(Probe::State::LOGGEDIN));
}

TEST(MapAlive, NotBeforeItJoinedOrWhileItSwitches) {
  EXPECT_FALSE(Probe::alive_keeps_session(Probe::State::DEFAULT));
  EXPECT_FALSE(Probe::alive_keeps_session(Probe::State::SWITCHING));
}
