#include "gtest/gtest.h"

#include "items/consumables.h"

// A potion gives its value at its rate (CIngSTATUS::UpdateIngPOTION).

TEST(Potions, GivesItsValueAtItsRate) {
  // 300 at 100 a second: three seconds.
  auto potion = *Items::potion(62, 300, 100);
  EXPECT_EQ(100, Items::step(potion, 1000));
  EXPECT_FALSE(Items::done(potion));
  EXPECT_EQ(150, Items::step(potion, 1500));
  EXPECT_EQ(50, Items::step(potion, 5000));
  EXPECT_TRUE(Items::done(potion));
}

TEST(Potions, NothingToGiveIsNoPotion) {
  EXPECT_FALSE(Items::potion(62, 0, 100));
  EXPECT_FALSE(Items::potion(62, 100, 0));
}

TEST(Potions, OnlyAReplaceableOneOfTheSameOrAHigherStateTakesOver) {
  const auto going = *Items::potion(63, 600, 200);
  EXPECT_TRUE(Items::yields_to(going, 63, true));
  EXPECT_TRUE(Items::yields_to(going, 64, true));
  EXPECT_FALSE(Items::yields_to(going, 62, true));
  EXPECT_FALSE(Items::yields_to(going, 64, false));
}
