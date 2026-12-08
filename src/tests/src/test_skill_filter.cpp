#include "gtest/gtest.h"

#include "skills/filter.h"

// Whom a skill may be used on.

using namespace SkillFilter;

namespace {
Target player() { return {.is_player = true, .allied = true, .alive = true}; }
Target monster() { return {.is_monster = true, .alive = true}; }
Target me() {
  auto t = player();
  t.is_caster = true;
  return t;
}
}  // namespace

TEST(SkillFilter, SelfAndParty) {
  EXPECT_TRUE(passes(0, me()));
  EXPECT_FALSE(passes(0, player()));
  // Without a party, the party is oneself.
  EXPECT_TRUE(passes(1, me()));
  EXPECT_FALSE(passes(1, player()));
  auto member = player();
  member.caster_in_party = member.same_party = true;
  EXPECT_TRUE(passes(1, member));
  auto stranger = player();
  stranger.caster_in_party = true;
  EXPECT_FALSE(passes(1, stranger));
}

TEST(SkillFilter, AlliesEnemiesAndKinds) {
  EXPECT_TRUE(passes(3, player()));
  EXPECT_FALSE(passes(3, monster()));
  EXPECT_TRUE(passes(4, monster()));
  EXPECT_FALSE(passes(4, player()));
  EXPECT_TRUE(passes(5, monster()));
  EXPECT_FALSE(passes(5, player()));
  EXPECT_FALSE(passes(6, player()));
  auto foe = player();
  foe.allied = false;
  EXPECT_TRUE(passes(6, foe));
  EXPECT_TRUE(passes(7, player()));
  EXPECT_FALSE(passes(7, monster()));
  EXPECT_TRUE(passes(8, player()));
  EXPECT_TRUE(passes(8, monster()));
  EXPECT_TRUE(passes(10, monster()));
  EXPECT_FALSE(passes(10, player()));
  // No clans on the map server.
  EXPECT_FALSE(passes(2, player()));
}

TEST(SkillFilter, TheDeadPassNothingButResurrection) {
  auto dead = monster();
  dead.alive = false;
  for (uint16_t filter = 0; filter <= 10; ++filter) EXPECT_FALSE(passes(filter, dead)) << filter;
  auto dead_ally = player();
  dead_ally.alive = false;
  EXPECT_TRUE(passes(dead_user, dead_ally));
  EXPECT_FALSE(passes(dead_user, player()));
  auto dead_foe = dead_ally;
  dead_foe.allied = false;
  EXPECT_FALSE(passes(dead_user, dead_foe));
  EXPECT_FALSE(passes(11, player()));
}
