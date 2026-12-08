#include "gtest/gtest.h"

#include "combat/experience.h"
#include "components/basic_info.h"
#include "components/level.h"
#include "components/life.h"
#include "components/stats.h"
#include "kit/gm_kit.h"
#include "srv_levelup.h"
#include "srv_quest_data_reply.h"
#include "srv_quest_reward_set_value.h"

// /set, /exp and /level: on the GM itself at 200, on another player at 300.

using GmKit::say;
using RoseCommon::Packet::SrvQuestDataReply;
using RoseCommon::Packet::SrvQuestRewardSetValue;

TEST(GmProgress, SetChangesAnAbilityAndTellsTheClientAsAQuestRewardWould) {
  auto es = TestKit::entity_system();
  auto& registry = es->registry();
  const auto me = GmKit::character(*es, 1, GmKit::gm);
  EXPECT_EQ("Player1: str 55", say(*es, me, "/set str 55"));
  EXPECT_EQ(55, registry.get<Component::Stats>(me).str);
  const auto replies = GmKit::sent<SrvQuestDataReply>(*es);
  ASSERT_EQ(2u, replies.size());
  EXPECT_EQ(SrvQuestDataReply::TRIGGER_SUCCESS, replies[0].second->get_result());
  const auto set = GmKit::sent<SrvQuestRewardSetValue>(*es);
  ASSERT_EQ(1u, set.size());
  EXPECT_EQ(me, set[0].first.entity);
  EXPECT_EQ(SrvQuestRewardSetValue::STR, set[0].second->get_type());
  EXPECT_EQ(55, set[0].second->get_value());
}

TEST(GmProgress, SetHoldsAValueToItsLimits) {
  auto es = TestKit::entity_system();
  auto& registry = es->registry();
  const auto me = GmKit::character(*es, 1, GmKit::gm);
  EXPECT_EQ("Player1: hp 100", say(*es, me, "/set hp 5000"));
  EXPECT_EQ("Player1: statpoints 0", say(*es, me, "/set statpoints -4"));
  EXPECT_EQ(0u, registry.get<Component::BasicInfo>(me).statPoints);
}

TEST(GmProgress, SetRefusesLevelsUnknownAbilitiesAndTheDeadsHealth) {
  auto es = TestKit::entity_system();
  auto& registry = es->registry();
  const auto me = GmKit::character(*es, 1, GmKit::gm);
  EXPECT_EQ("Levels and experience go through /level and /exp, which hand out each level's points",
            say(*es, me, "/set level 50"));
  EXPECT_EQ(GmKit::wrong("Unknown ability 'luck'; abilities: str dex int con cha sen job statpoints skillpoints hp "
                         "mp stamina union",
                         "/set"),
            say(*es, me, "/set luck 5"));
  EXPECT_EQ(GmKit::wrong("'lots' is not a valid value: a whole number", "/set"), say(*es, me, "/set str lots"));
  registry.get<Component::Life>(me).hp = 0;
  EXPECT_EQ("Player1 is dead: setting HP raises nobody", say(*es, me, "/set hp 50"));
}

TEST(GmProgress, AnotherPlayerNeedsTheHigherLevel) {
  auto es = TestKit::entity_system();
  auto& registry = es->registry();
  const auto gm = GmKit::character(*es, 1, GmKit::gm);
  const auto admin = GmKit::character(*es, 2, GmKit::admin);
  const auto player = GmKit::character(*es, 3, GmKit::player);
  EXPECT_EQ("No permission for /set on another: only for yourself", say(*es, gm, "/set str 50 Player3"));
  EXPECT_EQ("Player3: str 50", say(*es, admin, "/set str 50 Player3"));
  EXPECT_EQ(50, registry.get<Component::Stats>(player).str);
  EXPECT_EQ("No permission for /exp on another: only for yourself", say(*es, gm, "/exp 5 Player3"));
  EXPECT_EQ("No permission for /level on another: only for yourself", say(*es, gm, "/level 5 Player3"));
  EXPECT_EQ("Player1: str 50", say(*es, gm, "/set str 50 Player1"));
}

TEST(GmProgress, ExpIsEarnedAsAKillEarnsIt) {
  auto es = TestKit::entity_system();
  auto& registry = es->registry();
  const auto me = GmKit::character(*es, 1, GmKit::gm);
  registry.get<Component::Level>(me).level = 1;
  // Level 1 needs 184: one level and 16 left; (short)(2 * 0.8) + 10 = 11 points.
  EXPECT_EQ("Player1: 200 experience given; level 2, 16 experience, 21 stat points, 0 skill points",
            say(*es, me, "/exp 200"));
  EXPECT_EQ(1u, GmKit::sent<RoseCommon::Packet::SrvLevelup>(*es).size());
  EXPECT_EQ(GmKit::wrong("'0' is not a valid amount: a whole number, 1-4294967295", "/exp"), say(*es, me, "/exp 0"));
  registry.get<Component::Life>(me).hp = 0;
  EXPECT_EQ("Player1 is dead: the dead earn nothing", say(*es, me, "/exp 5"));
}

TEST(GmProgress, LevelGivesTheExperienceUpToItAndOnlyGoesUp) {
  auto es = TestKit::entity_system();
  auto& registry = es->registry();
  const auto me = GmKit::character(*es, 1, GmKit::gm);
  registry.get<Component::Level>(me).level = 1;
  registry.get<Component::Level>(me).xp = 7;
  EXPECT_EQ("Player1: level 3, 0 experience, 33 stat points, 0 skill points", say(*es, me, "/level 3"));
  EXPECT_EQ("Player1 is level 3 already", say(*es, me, "/level 3"));
  EXPECT_EQ("Levels only go up: Player1 is level 3 (nothing takes one away)", say(*es, me, "/level 2"));
  EXPECT_EQ(GmKit::wrong("'211' is not a valid level: 1-210", "/level"), say(*es, me, "/level 211"));
}

TEST(GmProgress, ExpToALevelCountsTheDebtFirst) {
  Battle::Progress p;
  p.level = 1;
  p.xp = 4;
  p.penalty_xp = 10;
  // 184 + 294 + 10 - 4
  EXPECT_EQ(484u, Battle::exp_to_level(p, 3));
  EXPECT_EQ(0u, Battle::exp_to_level(p, 1));
}

TEST(GmProgress, TheConfigCanLowerTheOtherLevel) {
  auto es = TestKit::entity_system();
  const auto gm = GmKit::character(*es, 1, GmKit::gm);
  GmKit::character(*es, 3, GmKit::player);
  Gm::Levels levels;
  levels.set({{"/set other", GmKit::gm}});
  es->registry().ctx<Gm::Levels>() = levels;
  EXPECT_EQ("Player3: str 50", say(*es, gm, "/set str 50 Player3"));
}
