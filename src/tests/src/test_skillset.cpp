#include "gtest/gtest.h"

#include "components/faction.h"
#include "kit/test_kit.h"
#include "skills/skillset.h"

// Learning skills and raising their levels.

using namespace Skillset;

namespace {
SkillRow row(uint16_t family, uint16_t level, uint32_t points, uint16_t page) {
  SkillRow r;
  r.kind = 3;
  r.family = family;
  r.level = level;
  r.points = points;
  r.page = page;
  return r;
}

// Slash (100, 101 its level 2), Power Slash needing Slash 2 and level 20
// (110), a soldier's skill (120, class set 1), an emote on page 0 (11).
std::shared_ptr<const GameData> data() {
  auto d = std::make_shared<GameData>();
  d->skills[11] = row(11, 1, 0, 0);
  d->skills[100] = row(100, 1, 1, 1);
  d->skills[101] = row(100, 2, 2, 1);
  auto power_slash = row(110, 1, 1, 1);
  power_slash.needs_skills[0] = {100, 2};
  power_slash.needs_abilities[0] = {31, 20};
  d->skills[110] = power_slash;
  auto soldiers = row(120, 1, 1, 2);
  soldiers.class_set = 1;
  d->skills[120] = soldiers;
  auto unions = row(130, 1, 1, 2);  // for unions 2 and 4
  unions.unions = {2, 4, 0};
  d->skills[130] = unions;
  d->classes = {{0, {0, 0}}, {1, {0, 111}}};
  return d;
}

struct Book {
  std::unique_ptr<EntitySystem> es = TestKit::entity_system(data());
  Registry& registry = es->registry();
  Entity me = TestKit::character(*es, 1);
  uint32_t& points = registry.get<Component::BasicInfo>(me).skillPoints;
  uint16_t& job = registry.get<Component::BasicInfo>(me).job;
  uint16_t& level = registry.get<Component::Level>(me).level;
  RoseCommon::Skill& in(size_t slot) { return registry.get<Component::Skills>(me).skills[slot]; }
};
}  // namespace

TEST(Skillset, SkillsWithoutASlotTakeTheFirstFreeOneOfTheirPage) {
  const auto skills = place({{100, 1, std::nullopt}, {11, 1, 0}, {11, 1, std::nullopt}, {110, 1, 30}}, *data());
  EXPECT_EQ(100, skills.skills[31].get_id());
  EXPECT_EQ(11, skills.skills[0].get_id());
  EXPECT_EQ(11, skills.skills[1].get_id());
  EXPECT_EQ(110, skills.skills[30].get_id());
  EXPECT_EQ(1, skills.skills[31].get_level());
}

TEST(Skillset, ATakenOrBadSlotIsPlacedAgain) {
  const auto skills = place({{100, 1, 30}, {101, 2, 30}, {11, 1, 500}}, *data());
  EXPECT_EQ(100, skills.skills[30].get_id());
  EXPECT_EQ(101, skills.skills[31].get_id());
  EXPECT_EQ(11, skills.skills[0].get_id());
}

TEST(Skillset, LearningChecksPointsJobSkillsAndAbilities) {
  Book b;
  b.points = 3;
  b.job = 211;
  EXPECT_EQ(LearnError::NeedJob, learn(b.registry, b.me, 120).error());
  EXPECT_EQ(LearnError::NeedSkill, learn(b.registry, b.me, 110).error());
  EXPECT_EQ(30, learn(b.registry, b.me, 100).value());
  EXPECT_EQ(2u, b.points);
  EXPECT_EQ(100, b.in(30).get_id());
  EXPECT_EQ(LearnError::Known, learn(b.registry, b.me, 100).error());
  EXPECT_EQ(LearnError::Invalid, learn(b.registry, b.me, 999).error());
  // Slash 2, then Power Slash needs level 20.
  EXPECT_TRUE(level_up(b.registry, b.me, 30, 101));
  EXPECT_EQ(0u, b.points);
  b.points = 5;
  b.level = 12;
  EXPECT_EQ(LearnError::NeedAbility, learn(b.registry, b.me, 110).error());
  b.level = 20;
  EXPECT_EQ(31, learn(b.registry, b.me, 110).value());
  b.points = 0;
  EXPECT_EQ(LearnError::NoPoints, learn(b.registry, b.me, 120).error());
}

TEST(Skillset, AUnionsSkillIsForItsMembers) {
  Book b;
  b.points = 3;
  auto& in_union = b.registry.get<Component::Faction>(b.me).id;
  EXPECT_EQ(LearnError::NeedJob, learn(b.registry, b.me, 130).error());
  in_union = 3;
  EXPECT_EQ(LearnError::NeedJob, learn(b.registry, b.me, 130).error());
  in_union = 4;
  EXPECT_TRUE(learn(b.registry, b.me, 130).has_value());
}

TEST(Skillset, AFullPageHasNoSlot) {
  Book b;
  b.points = 1;
  for (uint16_t slot = page_size; slot < 2 * page_size; ++slot) b.in(slot).set_id(11);
  EXPECT_EQ(LearnError::NoSlot, learn(b.registry, b.me, 100).error());
  EXPECT_EQ(1u, b.points);
}

TEST(Skillset, ALevelUpHasToBeTheNextRowOfTheSameSkill) {
  Book b;
  b.in(30).set_id(100);
  b.in(30).set_level(1);
  b.points = 1;
  EXPECT_EQ(LevelError::Failed, level_up(b.registry, b.me, 30, 110).error());
  EXPECT_EQ(LevelError::Failed, level_up(b.registry, b.me, 31, 101).error());
  EXPECT_EQ(LevelError::NoPoints, level_up(b.registry, b.me, 30, 101).error());
  b.points = 2;
  EXPECT_TRUE(level_up(b.registry, b.me, 30, 101));
  EXPECT_EQ(101, b.in(30).get_id());
  EXPECT_EQ(2, b.in(30).get_level());
}

TEST(Skillset, RewardsGrantAndTakeSkillsWithoutChecks) {
  Book b;
  EXPECT_EQ(60, grant(b.registry, b.me, 120));
  // A higher level of a known skill replaces it in its slot.
  EXPECT_EQ(30, grant(b.registry, b.me, 100));
  EXPECT_EQ(30, grant(b.registry, b.me, 101));
  EXPECT_EQ(101, b.in(30).get_id());
  EXPECT_FALSE(grant(b.registry, b.me, 999));
  // Any level of the family, named by the one held.
  const auto forgotten = forget(b.registry, b.me, 100);
  ASSERT_TRUE(forgotten);
  EXPECT_EQ(101, forgotten->id);
  EXPECT_EQ(30, forgotten->slot);
  EXPECT_EQ(0, b.in(30).get_id());
  EXPECT_FALSE(forget(b.registry, b.me, 100));
}

TEST(Skillset, AResetForgetsAllPastTheFirstPageWithTheirPointsBack) {
  Book b;
  grant(b.registry, b.me, 11);
  grant(b.registry, b.me, 101);  // Slash 2: 1 + 2 points
  grant(b.registry, b.me, 120);  // 1 point
  const auto forgotten = reset(b.registry, b.me);
  ASSERT_EQ(2u, forgotten.size());
  EXPECT_EQ(101, forgotten[0].id);
  EXPECT_EQ(120, forgotten[1].id);
  EXPECT_EQ(4u, b.points);
  EXPECT_EQ(11, b.in(0).get_id());
  EXPECT_EQ(0, b.in(30).get_id());
}
