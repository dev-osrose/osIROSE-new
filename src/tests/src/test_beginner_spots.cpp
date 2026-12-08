#include "gtest/gtest.h"

#include "beginner_spots.h"

// The create screen's Start Point (CliCreateCharReq::zone): one of the five
// beginner spots on Birth Island (map 20), as the original's
// Proc_cli_CREATE_CHAR (s_BeginnerPOS, SHO_WS WS_ThreadSQL.cpp); a choice
// out of range gets a random one.

TEST(BeginnerSpots, EachChoiceIsItsSpotOnBirthIsland) {
  const auto never = [](uint32_t) -> uint32_t { ADD_FAILURE() << "rolled for a valid choice"; return 0; };
  const CharacterDb::Spot expected[] = {
      {530500, 539500}, {568700, 520222}, {568000, 473400}, {512100, 469900}, {499900, 515600}};
  for (uint16_t choice = 0; choice < 5; ++choice) {
    const auto spot = CharacterDb::beginner_spot(choice, never);
    EXPECT_EQ(20, spot.map) << choice;
    EXPECT_FLOAT_EQ(expected[choice].x, spot.x) << choice;
    EXPECT_FLOAT_EQ(expected[choice].y, spot.y) << choice;
  }
}

TEST(BeginnerSpots, AChoiceOutOfRangeGetsARandomOne) {
  const auto third = [](uint32_t n) -> uint32_t { EXPECT_EQ(5u, n); return 2; };
  const auto spot = CharacterDb::beginner_spot(7, third);
  EXPECT_FLOAT_EQ(568000, spot.x);
  EXPECT_FLOAT_EQ(473400, spot.y);
}

// Until it saves a revive point, a new character revives on Adventure Plains
// (ADVENTURE_ZONE, map 22): at the zone's start revive
// place, the revive point nearest its start (Get_StartRevivePOS), which
// JG01.lua gives as 5752.08,5108.01 m.
TEST(BeginnerSpots, TheFirstReviveIsOnAdventurePlains) {
  EXPECT_EQ(22, CharacterDb::first_revive.map);
  EXPECT_FLOAT_EQ(575208, CharacterDb::first_revive.x);
  EXPECT_FLOAT_EQ(510801, CharacterDb::first_revive.y);
}
