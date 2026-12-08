#include "gtest/gtest.h"

#include "items/make_formulas.h"

// Making's steps and the item made (CCal::Get*_WhenCreateITEM).

using namespace Items::making;

namespace {
Maker maker(int32_t con, int32_t sense, int32_t level, int32_t skill_level) {
  return {con, sense, level, skill_level, 100};
}
Recipe recipe(int32_t difficulty, int32_t quality, int32_t materials, int32_t material_quality) {
  return {difficulty, quality, materials, material_quality};
}
Steps steps_of(Maker m, Recipe r, std::vector<uint32_t> rolls) { return steps(m, r, rolls); }
}  // namespace

TEST(Making, TwoStepsPassWithLowRollsAndHighOnes) {
  auto s = steps_of(maker(50, 40, 10, 1), recipe(20, 32, 2, 30), {0, 0});
  EXPECT_EQ((std::array<int16_t, 4>{250, 325, 0, 0}), s.reached);
  EXPECT_EQ(std::nullopt, s.failed_at);
  EXPECT_EQ(10, s.plus);
  s = steps_of(maker(50, 40, 10, 1), recipe(20, 32, 2, 30), {99, 99});
  EXPECT_EQ((std::array<int16_t, 4>{599, 644, 0, 0}), s.reached);
  EXPECT_EQ(std::nullopt, s.failed_at);
  EXPECT_EQ(30, s.plus);
}

TEST(Making, FourSteps) {
  auto s = steps_of(maker(50, 40, 10, 1), recipe(20, 32, 4, 30), {50, 50, 50, 50});
  EXPECT_EQ((std::array<int16_t, 4>{426, 398, 650, 436}), s.reached);
  EXPECT_EQ(std::nullopt, s.failed_at);
  EXPECT_EQ(38, s.plus);
  s = steps_of(maker(90, 90, 10, 3), recipe(20, 32, 4, 60), {99, 99, 99, 99});
  EXPECT_EQ((std::array<int16_t, 4>{1708, 1288, 3939, 2277}), s.reached);
  EXPECT_EQ(60, s.plus);
}

TEST(Making, AStepThatFallsShortEndsIt) {
  auto s = steps_of(maker(20, 40, 40, 1), recipe(200, 150, 4, 10), {0, 0, 0, 0});
  EXPECT_EQ((std::array<int16_t, 4>{47, 0, 0, 0}), s.reached);
  EXPECT_EQ(std::optional<size_t>{0}, s.failed_at);
  EXPECT_EQ(-361, s.plus);
  s = steps_of(maker(50, 40, 10, 1), recipe(60, 80, 3, 28), {99, 0, 0});
  EXPECT_EQ((std::array<int16_t, 4>{571, 423, 0, 0}), s.reached);
  EXPECT_EQ(std::optional<size_t>{1}, s.failed_at);
  EXPECT_EQ(-12, s.plus);
}

TEST(Making, TheItemMade) {
  const auto m = maker(50, 40, 10, 1);
  const auto r = recipe(20, 32, 2, 30);
  const auto is = [](Made got, uint8_t durability, bool socket, bool appraised, uint16_t option) {
    return got.durability == durability && got.has_socket == socket && got.is_appraised == appraised &&
           got.option == option;
  };
  EXPECT_TRUE(is(made(m, r, 40, 0, 10, {0, 0, 0}), 55, false, true, 78));
  EXPECT_TRUE(is(made(m, r, 40, 0, 10, {99, 0, 99}), 24, false, false, 0));
  EXPECT_TRUE(is(made(m, r, 40, 1, 10, {0, 0, 0}), 55, true, true, 0));
  EXPECT_TRUE(is(made(m, r, 40, 2, 10, {0, 99, 0}), 55, false, true, 78));
  EXPECT_TRUE(is(made(m, r, 200, 0, 60, {0, 0, 0}), 100, false, true, 13));
  EXPECT_TRUE(is(made(maker(50, 300, 10, 1), r, 40, 2, 60, {0, 0, 0}), 81, true, true, 0));
  EXPECT_TRUE(is(made(maker(90, 300, 10, 3), recipe(60, 80, 2, 30), 40, 0, 60, {50, 0, 0}), 51, false, true, 197));
}
