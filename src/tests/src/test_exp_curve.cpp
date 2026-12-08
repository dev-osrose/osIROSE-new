#include "gtest/gtest.h"

#include "combat/experience.h"

#include <cstdint>

// need_raw_exp is the experience it takes to go from a level to the next
// (CCal::Get_NeedRawEXP): five piecewise polynomials stitched together at
// 15/50/100/139 with a clamp at 210. The stitching is what a typo would break,
// and a curve that drops would let a player lose levels by gaining experience.

using Battle::need_raw_exp;

TEST(ExpCurve, KnownValuesInEachBand) {
  // (1+3)(1+5)(1+10) * 0.7 = 184.8
  EXPECT_EQ(184u, need_raw_exp(1));
  // (15+3)(15+5)(15+10) * 0.7
  EXPECT_EQ(6300u, need_raw_exp(15));
  // (16-5)(18)(18) * 2.2 = 7840.8
  EXPECT_EQ(7840u, need_raw_exp(16));
  // (60-5)(62)(22) * 9
  EXPECT_EQ(675180u, need_raw_exp(60));
  // (120+27)(154)(340)
  EXPECT_EQ(7696920u, need_raw_exp(120));
  // (210-15)(217)(84) * 41
  EXPECT_EQ(145732860u, need_raw_exp(210));
}

TEST(ExpCurve, BandBoundariesUseTheExpectedFormula) {
  EXPECT_EQ(static_cast<uint64_t>((50 - 5) * (50 + 2) * (50 + 2) * 2.2), need_raw_exp(50));
  EXPECT_EQ(static_cast<uint64_t>((51 - 5) * (51 + 2) * (51 - 38) * 9), need_raw_exp(51));
  EXPECT_EQ(static_cast<uint64_t>((100 - 5) * (100 + 2) * (100 - 38) * 9), need_raw_exp(100));
  EXPECT_EQ(static_cast<uint64_t>((101 + 27) * (101 + 34) * (101 + 220)), need_raw_exp(101));
  EXPECT_EQ(static_cast<uint64_t>((139 + 27) * (139 + 34) * (139 + 220)), need_raw_exp(139));
  EXPECT_EQ(static_cast<uint64_t>((140 - 15) * (140 + 7) * (140 - 126) * 41), need_raw_exp(140));
}

// A wrong coefficient at a seam shows up here even if the hand-worked values
// above were all copied from the same mistake.
TEST(ExpCurve, IsStrictlyIncreasingUpToTheCap) {
  for (uint16_t level = 2; level <= Battle::max_level; ++level) {
    EXPECT_GT(need_raw_exp(level), need_raw_exp(level - 1)) << "at level " << level;
  }
}

TEST(ExpCurve, ClampsAtTheMaxLevel) {
  EXPECT_EQ(need_raw_exp(210), need_raw_exp(211));
  EXPECT_EQ(need_raw_exp(210), need_raw_exp(1000));
}
