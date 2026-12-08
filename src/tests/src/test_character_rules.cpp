#include "gtest/gtest.h"

#include "character_db.h"

// What a new character may be: the create screen's looks, and a name that
// shows as what it is.

TEST(CharacterRules, OnlyTheCreateScreensLooks) {
  EXPECT_TRUE(CharacterDb::valid_looks(0, 1, 0, 0));
  EXPECT_TRUE(CharacterDb::valid_looks(1, 43, 20, 11));
  EXPECT_FALSE(CharacterDb::valid_looks(2, 1, 0, 0));    // no such race on the screen
  EXPECT_FALSE(CharacterDb::valid_looks(0, 2, 0, 0));    // faces go 1, 8, 15 ... 43
  EXPECT_FALSE(CharacterDb::valid_looks(0, 1, 3, 0));    // hairs go 0, 5 ... 20
  EXPECT_FALSE(CharacterDb::valid_looks(0, 1, 0, 12));   // stones garnet to turquoise
  EXPECT_FALSE(CharacterDb::valid_looks(255, 255, 255, 255));
}

TEST(CharacterRules, NamesThatShowAsWhatTheyAre) {
  for (const std::string good : {"Raven", "a", "Kim_99", "Élodie", "\xed\x95\x9c\xea\xb8\x80", "abcdefghijklmnopqrst"}) {
    EXPECT_TRUE(CharacterDb::valid_name(good)) << good;
  }
  for (const std::string bad : {
           "",                             // empty
           "abcdefghijklmnopqrstu",        // 21 characters
           "two words",                    // whitespace
           "tab\there",                    // control
           "zero\xe2\x80\x8bwidth",        // U+200B zero width space
           "\xe2\x80\xaeRTL",              // U+202E right-to-left override
           "\xe3\x85\xa4",                 // U+3164 Hangul filler: shows as nothing
           "soft\xc2\xad" "hyphen",        // U+00AD soft hyphen
           "bad\xff" "utf8",               // not UTF-8 at all
           "Server", "SYSTEM", "gm", "staff",  // the server speaks as these
       }) {
    EXPECT_FALSE(CharacterDb::valid_name(bad)) << bad;
  }
}
