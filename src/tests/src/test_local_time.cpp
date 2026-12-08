#include "gtest/gtest.h"

#include "local_time.h"

using namespace std::chrono;

namespace {
Core::LocalTime at(year_month_day date, hours h, minutes m) { return Core::local_time(local_days{date} + h + m); }
}  // namespace

// The numbering the quest and AI conditions were written against: the
// original's SYSTEMTIME, wDay 1 - 31 and wDayOfWeek 0 (Sunday) - 6.
TEST(LocalTimeTest, FieldsAreNumberedAsTheOriginals) {
  const auto monday = at(2026y / December / 7, 13h, 45min);
  EXPECT_EQ(13 * 60 + 45, monday.minute);
  EXPECT_EQ(7, monday.month_day);
  EXPECT_EQ(1, monday.week_day);

  const auto sunday = at(2026y / December / 6, 0h, 0min);
  EXPECT_EQ(0, sunday.minute);
  EXPECT_EQ(6, sunday.month_day);
  EXPECT_EQ(0, sunday.week_day);

  const auto saturday = at(2026y / October / 31, 23h, 59min);
  EXPECT_EQ(23 * 60 + 59, saturday.minute);
  EXPECT_EQ(31, saturday.month_day);
  EXPECT_EQ(6, saturday.week_day);
}

TEST(LocalTimeTest, NowIsAValidLocalTime) {
  const auto now = Core::local_now();
  EXPECT_GE(now.minute, 0);
  EXPECT_LT(now.minute, 24 * 60);
  EXPECT_GE(now.month_day, 1);
  EXPECT_LE(now.month_day, 31);
  EXPECT_GE(now.week_day, 0);
  EXPECT_LE(now.week_day, 6);
}
