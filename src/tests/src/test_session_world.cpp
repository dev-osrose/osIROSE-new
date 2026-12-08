#include "gtest/gtest.h"

#include "session_world.h"

// "Return to Select Menu" leaves an empty world address; the
// next Start must still be a fresh join with the character's data.
TEST(SessionWorld, NoWorldAddressIsAFreshJoin) { EXPECT_FALSE(switching_maps(std::nullopt)); }

TEST(SessionWorld, AnEmptyOneAfterReturnToSelectIsAFreshJoin) { EXPECT_FALSE(switching_maps("")); }

TEST(SessionWorld, AnAddressIsAMapSwitch) { EXPECT_TRUE(switching_maps("127.0.0.1")); }
