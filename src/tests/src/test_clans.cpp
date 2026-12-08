#include "gtest/gtest.h"

#include "clans_fixture.h"
#include "srv_clan_chat.h"

// Clans on the character server (CThreadGUILD):
// coming and going, founding, inviting and answering, kicks, ranks,
// handing over, disbanding, texts, the roster, chat.


TEST_F(ClansTest, ComingOnlineLoadsTheClanAndTheMembersHear) {
  with(wolves({member(1, "Ann", Rank::master), member(2, "Bob", Rank::commander)}));
  core.offline(2, out);
  out = {};
  core.online(2, "Bob", 51, 211, out);
  ASSERT_EQ(1u, out.effects.size());
  EXPECT_EQ(Effect::Kind::Load, out.effects[0].kind);
  core.loaded(2, wolves({member(1, "Ann", Rank::master), member(2, "Bob", Rank::commander)}), out);
  ASSERT_NE(nullptr, first(2, Result::DATA));
  EXPECT_EQ(7u, first(2, Result::DATA)->get_clan().get_id().get_id());
  EXPECT_EQ("Wolves", first(2, Result::DATA)->get_name());
  for (const auto& skill : first(2, Result::DATA)->get_clan().get_skills()) EXPECT_EQ(0, skill.get_id());  // none
  ASSERT_NE(nullptr, first(1, Result::MEMBER_LOGIN));
  EXPECT_EQ(51, first(1, Result::MEMBER_LOGIN)->get_row().get_level());
  ASSERT_TRUE(shown(2) && *shown(2));
  EXPECT_EQ(Rank::commander, (*shown(2))->rank);

  out = {};
  core.offline(2, out);
  ASSERT_NE(nullptr, first(1, Result::MEMBER_LOGOUT));
  EXPECT_EQ(0xFF, first(1, Result::MEMBER_LOGOUT)->get_row().get_channel());
}

TEST_F(ClansTest, FoundingAsksTheDatabaseAndAFailureGivesTheFeeBack) {
  with(wolves(), {{5, "Eve"}});
  core.create(5, "W", "x", 1, 2, out);  // a name too short
  EXPECT_TRUE(out.effects.empty());
  EXPECT_TRUE(refunded(5));
  EXPECT_NE(nullptr, first(5, Result::CREATE_FAILED));

  out = {};
  core.create(1, "Pack", "x", 1, 2, out);  // in a clan already
  EXPECT_TRUE(refunded(1));

  out = {};
  core.create(5, "Pack", "Run", 1, 2, out);
  ASSERT_EQ(1u, out.effects.size());
  EXPECT_EQ(Effect::Kind::Found, out.effects[0].kind);
  EXPECT_EQ("Pack", out.effects[0].name);
  out = {};
  core.founded(5, std::nullopt, out);  // the name taken
  EXPECT_TRUE(refunded(5));
  EXPECT_NE(nullptr, first(5, Result::DUPLICATE_NAME));

  core.create(5, "Pack", "Run", 1, 2, out);
  out = {};
  Clan pack;
  pack.id = 8;
  pack.name = "Pack";
  pack.members = {member(5, "Eve", Rank::master)};
  core.founded(5, pack, out);
  ASSERT_NE(nullptr, first(5, Result::CREATED));
  EXPECT_EQ(Rank::master, static_cast<uint8_t>(first(5, Result::CREATED)->get_clan().get_id().get_rank()));
  ASSERT_TRUE(shown(5) && *shown(5));
  EXPECT_EQ(8u, (*shown(5))->id);
  EXPECT_FALSE(refunded(5));
}

TEST_F(ClansTest, OnlyAKeptInviteFromASubMasterCanBeAnswered) {
  with(wolves(), {{5, "Eve"}});
  core.answer(5, "Ann", true, out);  // no invite
  EXPECT_TRUE(out.sends.empty());
  core.invite(3, "Eve", out);  // a junior cannot
  EXPECT_TRUE(told(5).empty());
  core.invite(1, "eve", out);
  ASSERT_NE(nullptr, first(5, Result::INVITED));
  EXPECT_EQ("Ann", first(5, Result::INVITED)->get_inviter());
  out = {};
  core.answer(5, "Ann", true, out);
  ASSERT_EQ(1u, out.effects.size());
  EXPECT_EQ(Effect::Kind::Join, out.effects[0].kind);
  ASSERT_NE(nullptr, first(5, Result::JOINED));
  EXPECT_EQ(4, first(5, Result::JOINED)->get_clan().get_member_count());
  ASSERT_NE(nullptr, first(2, Result::JOIN_MEMBER));
  EXPECT_EQ("Eve", first(2, Result::JOIN_MEMBER)->get_member());
  EXPECT_NE(nullptr, first(2, Result::MEMBER_JOB_LEVEL));
  EXPECT_TRUE(shown(5) && *shown(5));
}

TEST_F(ClansTest, ARefusalAndAFullClan) {
  std::vector<Member> many{member(1, "Ann", Rank::master)};
  for (CharId id = 100; id < 100 + max_members[0] - 1; ++id) many.push_back(member(id, "M", Rank::junior));
  with(wolves(many), {{5, "Eve"}, {6, "Fay"}});
  core.invite(1, "Eve", out);
  EXPECT_NE(nullptr, first(1, Result::JOIN_FULL));
  EXPECT_TRUE(told(5).empty());
  core.invite(1, "Nobody", out);
  EXPECT_NE(nullptr, first(1, Result::JOIN_FAILED));
}

TEST_F(ClansTest, AKickNeedsAHigherRankThanTheTarget) {
  with(wolves());
  core.kick(2, "Ann", out);  // a commander cannot kick
  EXPECT_TRUE(out.effects.empty());
  core.kick(1, "Cid", out);
  ASSERT_EQ(1u, out.effects.size());
  EXPECT_EQ(Effect::Kind::Leave, out.effects[0].kind);
  EXPECT_EQ(3u, out.effects[0].who);
  ASSERT_NE(nullptr, first(2, Result::KICK));
  EXPECT_EQ("Cid", first(2, Result::KICK)->get_member());
  ASSERT_TRUE(shown(3));
  EXPECT_FALSE(*shown(3));
}

TEST_F(ClansTest, PromotionsAreTheMastersWithinTheCaps) {
  with(wolves());
  core.step_rank(2, "Cid", true, out);  // not the master
  EXPECT_TRUE(out.effects.empty());
  core.step_rank(1, "Bob", true, out);  // commander to sub-master: one at level 1
  ASSERT_EQ(1u, out.effects.size());
  EXPECT_EQ(Rank::sub_master, out.effects[0].rank);
  ASSERT_NE(nullptr, first(2, Result::POSITION));
  EXPECT_EQ("Ann", first(2, Result::POSITION)->get_by());
  ASSERT_TRUE(shown(2) && *shown(2));
  EXPECT_EQ(Rank::sub_master, (*shown(2))->rank);
  out = {};
  core.step_rank(1, "Bob", true, out);  // not to master
  EXPECT_TRUE(out.effects.empty());
  core.step_rank(1, "Cid", false, out);
  core.step_rank(1, "Cid", false, out);  // not below penalty
  ASSERT_EQ(1u, out.effects.size());
  EXPECT_EQ(Rank::penalty, out.effects[0].rank);
}

TEST_F(ClansTest, TheMasterHandsOverToACommanderAndCannotQuit) {
  with(wolves());
  core.quit(1, out);
  EXPECT_TRUE(out.effects.empty());
  core.hand_over(1, "Cid", out);  // a junior
  EXPECT_TRUE(out.effects.empty());
  core.hand_over(1, "Bob", out);
  ASSERT_EQ(2u, out.effects.size());
  EXPECT_EQ(Rank::master, out.effects[0].rank);
  EXPECT_EQ(Rank::commander, out.effects[1].rank);
  out = {};
  core.quit(1, out);
  ASSERT_EQ(1u, out.effects.size());
  EXPECT_EQ(Effect::Kind::Leave, out.effects[0].kind);
  ASSERT_NE(nullptr, first(2, Result::QUIT));
  EXPECT_EQ("Ann", first(2, Result::QUIT)->get_member());
}

TEST_F(ClansTest, DisbandingNeedsTheMasterAlone) {
  with(wolves());
  core.disband(1, out);
  EXPECT_TRUE(out.effects.empty());
  out = {};
  Clans::Core alone;
  alone.online(1, "Ann", 50, 211, out);
  alone.loaded(1, wolves({member(1, "Ann", Rank::master)}), out);
  out = {};
  alone.disband(1, out);
  ASSERT_EQ(1u, out.effects.size());
  EXPECT_EQ(Effect::Kind::Disband, out.effects[0].kind);
  EXPECT_NE(nullptr, first(1, Result::DESTROYED));
  ASSERT_TRUE(shown(1));
  EXPECT_FALSE(*shown(1));
}

TEST_F(ClansTest, TextsAreTheMastersAndKeptClean) {
  with(wolves());
  core.set_slogan(2, "mine", out);
  EXPECT_TRUE(out.effects.empty());
  core.set_notice(1, "a\x01" "b\nc", out);
  ASSERT_EQ(1u, out.effects.size());
  EXPECT_EQ("ab\nc", out.effects[0].notice.value());
  ASSERT_NE(nullptr, first(3, Result::MOTD));
  EXPECT_EQ("ab\nc", first(3, Result::MOTD)->get_text());
  EXPECT_EQ(slogan_chars, Clans::slogan(std::string(200, 's')).size());
  EXPECT_EQ("ab", Clans::slogan("a\nb"));
}

TEST_F(ClansTest, TheRosterAndChatReachTheMembers) {
  with(wolves({member(1, "Ann", Rank::master), member(2, "Bob", Rank::commander)}), {{5, "Eve"}});
  core.offline(2, out);
  out = {};
  core.roster(1, out);
  ASSERT_NE(nullptr, first(1, Result::ROSTER));
  const auto rows = first(1, Result::ROSTER)->get_members();
  ASSERT_EQ(2u, rows.size());
  EXPECT_EQ(1, rows[0].get_channel());
  EXPECT_EQ(0xFF, rows[1].get_channel());

  out = {};
  core.chat(1, "hi", out);
  ASSERT_EQ(1u, out.sends.size());  // Ann herself; Bob is offline, Eve no member
  const auto* line = dynamic_cast<const SrvClanChat*>(out.sends[0].packet.get());
  ASSERT_NE(nullptr, line);
  EXPECT_EQ("Ann", line->get_sender());
  EXPECT_EQ("hi", line->get_message());
}

TEST(ClanRules, RankCapsAndNames) {
  EXPECT_EQ(1u, rank_cap(Rank::sub_master, 1));
  EXPECT_EQ(3u, rank_cap(Rank::sub_master, 7));
  EXPECT_EQ(3u, rank_cap(Rank::commander, 1));
  EXPECT_EQ(3u, rank_cap(Rank::veteran, 1));
  EXPECT_TRUE(valid_name("Wolves"));
  EXPECT_FALSE(valid_name("W"));
  EXPECT_FALSE(valid_name("Big Wolves"));
  EXPECT_FALSE(valid_name(std::string(21, 'w')));
}
