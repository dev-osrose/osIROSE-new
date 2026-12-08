#include "gtest/gtest.h"

#include "skills/effects.h"

// States.

using namespace Effects;
using namespace std::chrono_literals;

namespace {
const Clock::time_point start{};

Component::State state(int32_t value, std::chrono::milliseconds ends, uint16_t status = 1) {
  return {status, 2, value, start + ends};
}
}  // namespace

TEST(Effects, FlagsFollowTheClient) {
  EXPECT_EQ(0x1u, flag(1));
  EXPECT_EQ(0x4u, flag(3));
  EXPECT_EQ(0x10u, flag(4));
  EXPECT_EQ(0x20000000u, flag(29));
  EXPECT_EQ(0x80000000u, flag(Kind::TAUNT));
  EXPECT_EQ(0x40000000u, flag(Kind::REVIVE));
  EXPECT_EQ(0u, flag(30));
}

TEST(Effects, AStateGivesWayToAStrongerOneThatMayStack) {
  Component::States s;
  EXPECT_TRUE(apply(s, Kind::INC_ATTACK, false, state(10, 100ms)));
  EXPECT_FALSE(apply(s, Kind::INC_ATTACK, false, state(20, 100ms)));
  EXPECT_TRUE(apply(s, Kind::INC_ATTACK, true, state(20, 200ms)));
  EXPECT_FALSE(apply(s, Kind::INC_ATTACK, true, state(5, 200ms)));
  EXPECT_EQ(120, adjust(s, 100, Kind::INC_ATTACK, Kind::DEC_ATTACK, 10));
  EXPECT_EQ(flag(Kind::INC_ATTACK), flags(s));
  EXPECT_TRUE(expire(s, start + 150ms).empty());
  EXPECT_EQ(std::vector<uint16_t>{Kind::INC_ATTACK}, expire(s, start + 200ms));
  EXPECT_TRUE(s.by_kind.empty());
}

TEST(Effects, AdjustKeepsItsFloor) {
  Component::States s;
  apply(s, Kind::DEC_ATTACK, false, state(500, 100ms));
  EXPECT_EQ(10, adjust(s, 100, Kind::INC_ATTACK, Kind::DEC_ATTACK, 10));
}

TEST(Effects, ABadStateLandsOverTheRoll) {
  // 50 × (20 + 30 + 20) / (40 × 0.6 + 5 + 11) = 3500 / 40 = 87.5.
  EXPECT_TRUE(bad_lands(50, 10, 30, 40, 11, 87));
  EXPECT_FALSE(bad_lands(50, 10, 30, 40, 11, 88));
  EXPECT_FALSE(bad_lands(50, 10, 30, 100000, 0, 1));
}

TEST(Effects, AGoodStateLandsByTheLevelGap) {
  EXPECT_TRUE(good_lands(50, 0, 50));
  EXPECT_FALSE(good_lands(50, 0, 51));
  EXPECT_FALSE(good_lands(50, 60, 1));
}

TEST(Effects, EachClearTakesItsOwnSort) {
  // Status 2 is bad, the rest good.
  const auto profit = [](uint16_t status) { return static_cast<int32_t>(status == 2); };
  const auto ended = [&](uint16_t clearing) {
    Component::States s;
    apply(s, Kind::INC_ATTACK, false, state(1, 1000ms, 1));
    apply(s, Kind::DEC_DEFENCE, false, state(1, 1000ms, 2));
    apply(s, Kind::TAUNT, false, state(1, 1000ms, 3));
    apply(s, Kind::DISGUISE, false, state(1, 1000ms, 1));
    clear(s, clearing, profit, start + 10ms);
    return expire(s, start + 10ms);
  };
  EXPECT_EQ((std::vector<uint16_t>{Kind::INC_ATTACK, Kind::DISGUISE}), ended(Kind::CLEAR_GOOD));
  EXPECT_EQ((std::vector<uint16_t>{Kind::DEC_DEFENCE, Kind::TAUNT}), ended(Kind::CLEAR_BAD));
  EXPECT_EQ((std::vector<uint16_t>{Kind::INC_ATTACK, Kind::DEC_DEFENCE, Kind::DISGUISE}), ended(Kind::CLEAR_ALL));
  EXPECT_EQ(std::vector<uint16_t>{Kind::DISGUISE}, ended(Kind::CLEAR_INVISIBLE));
}

TEST(Effects, TheShownValuesFollowTheFlagBits) {
  Component::States s;
  apply(s, Kind::DEC_MOVE_SPEED, false, state(80, 1000ms));
  apply(s, Kind::INC_ATTACK, false, state(5, 1000ms));
  apply(s, Kind::INC_MAX_HP, false, state(120, 1000ms));
  apply(s, Kind::DEC_ATTACK_SPEED, false, state(40000, 1000ms));
  const auto [shown_flags, values] = shown(s);
  EXPECT_EQ(flags(s), shown_flags);
  // Attack up has no value; a value past a short is held at its limit.
  EXPECT_EQ((std::vector<int16_t>{120, 80, 32767}), values);
  EXPECT_EQ(0u, shown(Component::States{}).first);
}

TEST(Effects, TheGoodAndBadMasksAreTheOriginals) {
  EXPECT_EQ(0x1E155570u, good_flags());
  EXPECT_EQ(0u, good_flags() & bad_flags());
  EXPECT_EQ(flag(Kind::SLEEP), bad_flags() & flag(Kind::SLEEP));
}

TEST(Effects, GettingOnACartTakesTheGoodStatesOff) {
  Component::States s;
  apply(s, Kind::INC_ATTACK, false, state(1, 1000ms));
  apply(s, Kind::DEC_ATTACK, false, state(1, 1000ms));
  clear_all_good(s);
  EXPECT_EQ(flag(Kind::DEC_ATTACK), flags(s));
}
