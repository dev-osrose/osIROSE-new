#include "gtest/gtest.h"

#include "items/craft_formulas.h"

// Refining (CCal::Get*_WhenUpgradeEQUIP) and taking apart
// (CCal::Get*_WhenBreakup*).

namespace refining = Items::refining;
namespace disassembly = Items::disassembly;

namespace {
refining::Refined item(uint8_t grade, uint8_t durability, uint16_t quality, uint16_t material_quality) {
  return {grade, durability, quality, material_quality, 100};
}
}  // namespace

TEST(Refining, WeaponsAndTheRestHaveTheirOwnRows) {
  EXPECT_EQ(4, refining::product_row(8, 3));
  EXPECT_EQ(14, refining::product_row(3, 3));
}

TEST(Refining, Costs) {
  EXPECT_EQ(324, refining::cost(2, 40, true));    // (2 + 4) * 60 * 0.9 MP
  EXPECT_EQ(2880, refining::cost(2, 40, false));  // 2 * 3 * 40 * 60 * 0.2 zuly
  EXPECT_EQ(216, refining::cost(0, 40, true));
  EXPECT_EQ(0, refining::cost(0, 40, false));     // grade 0 costs no zuly
}

TEST(Refining, TheChanceGrowsWithTheGradeAndFallsWithTheMaterial) {
  EXPECT_EQ(234, refining::chance(item(0, 50, 40, 50), 0));  // 2*3*370*61*320 / (50*230*110) + 200
  EXPECT_EQ(289, refining::chance(item(0, 50, 40, 50), 99));
  EXPECT_EQ(8591, refining::chance(item(8, 0, 100, 20), 99));  // past 2^31: no wrap, a sure failure
}

TEST(Refining, ASuccessRaisesTheGradeAndTheDurability) {
  const auto up = refining::outcome(item(0, 50, 40, 50), {0, 0, 0});  // (200 + 550 + 3 - 480) / 40 = 6
  EXPECT_TRUE(up.success);
  EXPECT_EQ(1, up.grade);
  EXPECT_EQ(56, up.durability);
  EXPECT_EQ(6, up.shown);
  EXPECT_EQ(120, refining::outcome(item(0, 118, 40, 50), {0, 0, 0}).durability);  // at most 120
}

TEST(Refining, AFailureCostsGradesAndDurability) {
  // (200 + 250 + 3 - 1120) / 40 = -16 (towards zero); 9 * 18 / 41 = 3.
  const auto down = refining::outcome(item(8, 10, 100, 20), {99, 0, 0});
  EXPECT_FALSE(down.success);
  EXPECT_EQ(5, down.grade);
  EXPECT_EQ(0, down.durability);
  EXPECT_EQ(0, down.shown);
  const auto less = refining::outcome(item(8, 40, 100, 20), {99, 0, 99});  // 9 * 18 / 140 = 1
  EXPECT_EQ(7, less.grade);
  EXPECT_EQ(24, less.shown);
}

TEST(Disassembly, Costs) {
  EXPECT_EQ(50, disassembly::gem_cost(40, 30, true));
  EXPECT_EQ(250, disassembly::gem_cost(40, 30, false));
  EXPECT_EQ(70, disassembly::cost(40, true));
  EXPECT_EQ(420, disassembly::cost(40, false));
}

TEST(Disassembly, AGemLosesAGradeNowAndThenAndALowOneIsLost) {
  using Gem = disassembly::Gem;
  const auto is = [](disassembly::GemOut out, Gem what, uint16_t id) { return out.what == what && out.id == id; };
  EXPECT_TRUE(is(disassembly::gem_out(302, 30, 24), Gem::Lost, 0));
  EXPECT_TRUE(is(disassembly::gem_out(302, 30, 25), Gem::Back, 302));
  EXPECT_TRUE(is(disassembly::gem_out(302, 40, 23), Gem::Degraded, 301));
  EXPECT_TRUE(is(disassembly::gem_out(302, 40, 24), Gem::Back, 302));
  EXPECT_TRUE(is(disassembly::gem_out(320, 180, 0), Gem::Back, 320));  // from quality 180 on, never
}

TEST(Disassembly, ARawMaterialIsGradedByTheItemsQuality) {
  EXPECT_EQ(51, disassembly::raw_material(426, 40));  // (426 - 421) * 10 + (40 - 20) / 12
  EXPECT_EQ(51, disassembly::raw_material(426, 5));   // 1 to 10, also below quality 20
  EXPECT_EQ(51, disassembly::raw_material(426, 10));
  EXPECT_EQ(60, disassembly::raw_material(426, 500));
  EXPECT_EQ(11, disassembly::raw_material(422, 33));
}

TEST(Disassembly, MoreDurableAndLessWornItemsGiveMore) {
  EXPECT_EQ(4u, disassembly::material_count(12, 0, 50, 1000));   // 12 * 111 * 225 / 60000 = 4.99
  EXPECT_EQ(6u, disassembly::material_count(12, 39, 50, 1000));  // 12 * 150 * 225 / 60000 = 6.75
  EXPECT_EQ(0u, disassembly::material_count(2, 0, 0, 100));      // not equipment: 0.4
  EXPECT_EQ(1u, disassembly::material_count(5, 39, 0, 100));
}
