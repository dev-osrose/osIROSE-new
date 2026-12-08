#include "gtest/gtest.h"

#include "starting_stats.h"

#include <filesystem>

// The races' starting stats, read from the converter's init_avatar.json (the
// game's INIT_AVATAR.STB): STR, DEX, INT, CON, CHARM and SENSE are its first
// six values.

namespace {
const std::filesystem::path fixture = std::filesystem::path(TEST_DATA_DIR) / "srv_data";
}

TEST(StartingStats, EachRaceHasItsRow) {
  const auto table = CharacterDb::load_starting_stats(fixture);
  ASSERT_EQ(2u, table.size());
  const auto stats = CharacterDb::starting_stats(table, 2);
  ASSERT_TRUE(stats);
  EXPECT_EQ(12, stats->str);
  EXPECT_EQ(10, stats->dex);
  EXPECT_EQ(13, stats->int_);
  EXPECT_EQ(10, stats->con);
  EXPECT_EQ(10, stats->charm);
  EXPECT_EQ(10, stats->sense);
}

TEST(StartingStats, ARaceWithoutARowHasNone) {
  const auto table = CharacterDb::load_starting_stats(fixture);
  EXPECT_FALSE(CharacterDb::starting_stats(table, 7));
}

TEST(StartingStats, NoFileMeansNoRows) {
  EXPECT_TRUE(CharacterDb::load_starting_stats(fixture / "missing").empty());
}

// Column 44 is the money a new character starts with (AVATAR_MONEY in the
// original's Proc_cli_CREATE_CHAR): 200 zuly in the game's data.
TEST(StartingStats, TheRowsZulyIsColumn44) {
  const auto table = CharacterDb::load_starting_stats(fixture);
  EXPECT_EQ(200u, CharacterDb::starting_stats(table, 0)->zuly);
  EXPECT_EQ(0u, CharacterDb::starting_stats(table, 2)->zuly);  // a short row: none
}
