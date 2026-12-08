#include "gtest/gtest.h"

#include "skills/skill_row.h"

// Skill rows read at the game's columns.

namespace {
std::vector<int32_t> row(std::initializer_list<std::pair<size_t, int32_t>> cells) {
  std::vector<int32_t> values(89, 0);
  for (const auto& [column, value] : cells) values[column] = value;
  return values;
}
}  // namespace

TEST(SkillRow, ColumnsAreTheGames) {
  const auto s = SkillRow::of(row({{1, 201}, {2, 1}, {3, 1}, {4, 2}, {5, 15}, {21, 54}, {23, 6}, {35, 41}, {45, 31},
                                   {46, 10}, {16, 17}, {17, 25}, {39, 100}, {40, 2}, {85, 9}, {86, 1}}));
  ASSERT_TRUE(s);
  EXPECT_TRUE(s->is_passive());
  EXPECT_EQ(201, s->family);
  EXPECT_EQ(1, s->level);
  EXPECT_EQ(1u, s->points);
  EXPECT_EQ(2, s->page);
  EXPECT_EQ((SkillRow::Change{54, 0, 6}), s->changes[0]);
  EXPECT_EQ(41, s->class_set);
  EXPECT_EQ((std::pair<uint16_t, int32_t>{31, 10}), s->needs_abilities[0]);
  EXPECT_EQ((std::pair<uint16_t, int32_t>{17, 25}), s->costs[0]);
  EXPECT_EQ((std::pair<uint16_t, uint16_t>{100, 2}), s->needs_skills[0]);
  EXPECT_EQ(9, s->level_up_money);
  EXPECT_EQ(1, s->ride_status);
}

TEST(SkillRow, TheCastingMotionColumns) {
  const auto s = SkillRow::of(row({{1, 7}, {5, 8}, {52, 31}, {53, 120}, {54, 57}, {55, 3}}));
  ASSERT_TRUE(s);
  EXPECT_EQ(31, s->casting_motion);
  EXPECT_EQ(120, s->casting_speed);
  EXPECT_EQ(57, s->casting_repeat);
  EXPECT_EQ(3, s->casting_repeats);
}

TEST(SkillRow, ARowWithoutATypeIsNoSkill) {
  EXPECT_FALSE(SkillRow::of(row({{1, 5}})));
  EXPECT_FALSE(SkillRow::of({}));
}

TEST(SkillRow, ShortRowsReadZeros) {
  const auto s = SkillRow::of({0, 9, 3, 0, 0, 2});
  ASSERT_TRUE(s);
  EXPECT_EQ(9, s->family);
  EXPECT_EQ(3, s->level);
  EXPECT_EQ(0, s->power);
}
