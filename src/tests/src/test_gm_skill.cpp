#include "gtest/gtest.h"

#include "kit/gm_kit.h"
#include "srv_skill_learn.h"

// /skill: learned without needs or points, forgotten, or reset, by a GM at
// 200 on itself and 300 on another.

using GmKit::say;
using RoseCommon::Packet::SrvSkillLearn;

namespace {
std::shared_ptr<const GameData> data() {
  auto d = std::make_shared<GameData>();
  for (const auto& [id, family, level, page] : std::initializer_list<std::tuple<uint16_t, uint16_t, uint16_t, uint16_t>>{
           {11, 11, 1, 0}, {100, 100, 1, 1}, {101, 100, 2, 1}}) {
    SkillRow r;
    r.kind = 3;
    r.family = family;
    r.level = level;
    r.points = 1;
    r.page = page;
    d->skills[id] = r;
  }
  return d;
}
}  // namespace

TEST(GmSkill, ASkillIsLearnedWithoutNeedsAndTold) {
  auto es = TestKit::entity_system(data());
  const auto me = GmKit::character(*es, 1, GmKit::gm);
  EXPECT_EQ("Player1: skill 100 in slot 30", say(*es, me, "/skill 100"));
  EXPECT_EQ("Player1: skill 101 in slot 30", say(*es, me, "/skill 101"));
  EXPECT_EQ(101, es->registry().get<Component::Skills>(me).skills[30].get_id());
  const auto told = GmKit::sent<SrvSkillLearn>(*es);
  ASSERT_EQ(1u, told.size());  // of the last command
  EXPECT_EQ(SrvSkillLearn::SUCCEEDED, told[0].second->get_result());
  EXPECT_EQ(101, told[0].second->get_id());
  EXPECT_EQ("No skill 999", say(*es, me, "/skill 999"));
}

TEST(GmSkill, ForgetAndReset) {
  auto es = TestKit::entity_system(data());
  const auto me = GmKit::character(*es, 1, GmKit::gm);
  say(*es, me, "/skill 11");
  say(*es, me, "/skill 101");
  EXPECT_EQ("Player1: skill 101 forgotten", say(*es, me, "/skill forget 100"));
  EXPECT_EQ("Player1 does not know skill 100", say(*es, me, "/skill forget 100"));
  say(*es, me, "/skill 101");
  EXPECT_EQ("Player1: 1 skills forgotten, 2 skill points", say(*es, me, "/skill reset"));
  EXPECT_EQ(11, es->registry().get<Component::Skills>(me).skills[0].get_id());
  const auto told = GmKit::sent<SrvSkillLearn>(*es);
  ASSERT_FALSE(told.empty());
  EXPECT_EQ(SrvSkillLearn::DELETE, told.back().second->get_result());
}

TEST(GmSkill, UsageAndAnotherPlayer) {
  auto es = TestKit::entity_system(data());
  const auto gm = GmKit::character(*es, 1, GmKit::gm);
  const auto admin = GmKit::character(*es, 2, GmKit::admin);
  GmKit::character(*es, 3, GmKit::player);
  EXPECT_EQ(GmKit::wrong("Missing arguments: got 0, needs at least 1", "/skill"), say(*es, gm, "/skill"));
  EXPECT_EQ(GmKit::wrong("'lots' is not a valid skill id: a whole number, 0-65535", "/skill"),
            say(*es, gm, "/skill lots"));
  EXPECT_EQ(GmKit::wrong("Missing arguments: got 1, needs at least 2", "/skill"), say(*es, gm, "/skill forget"));
  EXPECT_EQ("No permission for /skill on another: only for yourself", say(*es, gm, "/skill 100 Player3"));
  EXPECT_EQ("Player3: skill 100 in slot 30", say(*es, admin, "/skill 100 Player3"));
}
