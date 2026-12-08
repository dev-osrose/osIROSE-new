#include "gtest/gtest.h"

#include "cli_party_reply.h"
#include "cli_party_req.h"
#include "cli_party_rule.h"
#include "isc_party.h"
#include "parties.h"
#include "parties_kit.h"
#include "srv_party_chat.h"
#include "srv_party_levelexp.h"
#include "srv_party_member.h"
#include "srv_party_reply.h"
#include "srv_party_req.h"
#include "srv_party_rule.h"

// Parties on the character server, as the original's CParty: invites by
// object id on the inviter's map, answers, members leaving, kicked, the lead
// handed over or passed on when the leader goes, rules, chat; each member's
// map told its party (ISC_PARTY).

using namespace RoseCommon::Packet;
using Parties::CharId;

using namespace PartiesKit;

TEST_F(PartiesTest, AnInviteAcceptedMakesAPartyLedByTheInviter) {
  core.request(ann, CliPartyReq::CREATE, object(bob), out);
  const auto* invite = last<SrvPartyReq>(bob);
  ASSERT_NE(nullptr, invite);
  EXPECT_EQ(SrvPartyReq::CREATE, invite->get_type());
  EXPECT_EQ(object(ann), invite->get_source());
  EXPECT_EQ("Ann", invite->get_name());
  EXPECT_FALSE(core.party_of(ann));

  out.clear();
  core.reply(bob, CliPartyReply::ACCEPT_CREATE, object(ann), now, out);
  ASSERT_NE(nullptr, last<SrvPartyReply>(ann));
  EXPECT_EQ(SrvPartyReply::ACCEPT_CREATE, last<SrvPartyReply>(ann)->get_type());
  // The joiner: the party's level and exp, then the others (the leader).
  ASSERT_NE(nullptr, last<SrvPartyLevelexp>(bob));
  EXPECT_EQ(1, last<SrvPartyLevelexp>(bob)->get_level());
  const auto* list = last<SrvPartyMember>(bob);
  ASSERT_NE(nullptr, list);
  ASSERT_EQ(1u, list->get_members().size());
  EXPECT_EQ(ann, list->get_members(0).get_tag());
  EXPECT_EQ(object(ann), list->get_members(0).get_id());
  EXPECT_EQ("Ann", list->get_members(0).get_name());
  // The leader: the joiner.
  const auto* added = last<SrvPartyMember>(ann);
  ASSERT_NE(nullptr, added);
  EXPECT_EQ(SrvPartyMember::ONE, added->get_count());
  EXPECT_EQ(bob, added->get_members(0).get_tag());
  // Both maps know the party.
  for (const auto who : {ann, bob}) {
    const auto* isc = last<IscParty>(who);
    ASSERT_NE(nullptr, isc) << who;
    EXPECT_EQ(*core.party_of(ann), isc->get_party());
    EXPECT_EQ(ann, isc->get_leader());
    ASSERT_EQ(2u, isc->get_members().size());
    EXPECT_EQ(ann, isc->get_members(0).get_char_id());
    EXPECT_EQ("Bob", isc->get_members(1).get_name());
  }
  EXPECT_EQ((std::vector<CharId>{ann, bob}), members(ann));
}

TEST_F(PartiesTest, InvitesRefusedForWhomIsNotThereBusyOrOutOfLevel) {
  core.request(ann, CliPartyReq::CREATE, 999, out);
  ASSERT_NE(nullptr, last<SrvPartyReply>(ann));
  EXPECT_EQ(SrvPartyReply::NOT_FOUND, last<SrvPartyReply>(ann)->get_type());
  EXPECT_EQ(999u, last<SrvPartyReply>(ann)->get_source());

  party(bob, cid);
  out.clear();
  core.request(ann, CliPartyReq::CREATE, object(cid), out);
  EXPECT_EQ(SrvPartyReply::BUSY, last<SrvPartyReply>(ann)->get_type());

  out.clear();
  core.set_level(dan, 40, out);
  core.request(ann, CliPartyReq::CREATE, object(dan), out);
  EXPECT_EQ(SrvPartyReply::INVALID_LEVEL, last<SrvPartyReply>(ann)->get_type());
  EXPECT_EQ(object(dan), last<SrvPartyReply>(ann)->get_source());
  EXPECT_TRUE(sent<SrvPartyReq>(dan).empty());

  // Joining needs a party one leads; making one, none.
  out.clear();
  core.request(ann, CliPartyReq::JOIN, object(eve), out);
  core.request(cid, CliPartyReq::JOIN, object(eve), out);
  core.request(bob, CliPartyReq::CREATE, object(eve), out);
  EXPECT_TRUE(out.empty());
}

TEST_F(PartiesTest, OnlyTheInvitedMayAnswerAndOnlyItsInviter) {
  core.request(ann, CliPartyReq::CREATE, object(bob), out);
  core.reply(cid, CliPartyReply::ACCEPT_CREATE, object(ann), now, out);
  core.reply(bob, CliPartyReply::ACCEPT_CREATE, object(dan), now, out);
  EXPECT_FALSE(core.party_of(ann));
  EXPECT_FALSE(core.party_of(cid));
  // A refusal goes back to the inviter, with who refused.
  out.clear();
  core.reply(bob, CliPartyReply::REJECT_JOIN, object(ann), now, out);
  ASSERT_NE(nullptr, last<SrvPartyReply>(ann));
  EXPECT_EQ(SrvPartyReply::REJECT_JOIN, last<SrvPartyReply>(ann)->get_type());
  EXPECT_EQ(object(bob), last<SrvPartyReply>(ann)->get_source());
  // That answered it.
  core.reply(bob, CliPartyReply::ACCEPT_CREATE, object(ann), now, out);
  EXPECT_FALSE(core.party_of(ann));
}

TEST_F(PartiesTest, SixMembersAtMost) {
  for (const auto who : {bob, cid, dan, eve, fay}) party(ann, who);
  EXPECT_EQ(6u, members(ann).size());
  out.clear();
  party(ann, gus);
  ASSERT_NE(nullptr, last<SrvPartyReply>(gus));
  EXPECT_EQ(SrvPartyReply::FULL, last<SrvPartyReply>(gus)->get_type());
  EXPECT_FALSE(core.party_of(gus));
}

TEST_F(PartiesTest, AMemberLeavesAndAPartyOfOneIsNoMore) {
  party(ann, bob);
  party(ann, cid);
  out.clear();
  core.request(bob, CliPartyReq::LEAVE, 0, out);
  for (const auto who : {ann, cid}) {
    const auto* left = last<SrvPartyMember>(who);
    ASSERT_NE(nullptr, left) << who;
    EXPECT_EQ(SrvPartyMember::REMOVE, left->get_count());
    EXPECT_EQ(bob, left->get_tag());
    EXPECT_EQ(ann, left->get_leader());
  }
  // Its client leaves by itself; its map is told.
  EXPECT_TRUE(sent<SrvPartyMember>(bob).empty());
  ASSERT_NE(nullptr, last<IscParty>(bob));
  EXPECT_EQ(0u, last<IscParty>(bob)->get_party());
  EXPECT_FALSE(core.party_of(bob));

  out.clear();
  core.request(ann, CliPartyReq::LEAVE, 0, out);
  ASSERT_NE(nullptr, last<SrvPartyReply>(cid));
  EXPECT_EQ(SrvPartyReply::DESTROY, last<SrvPartyReply>(cid)->get_type());
  EXPECT_EQ(0u, last<IscParty>(cid)->get_party());
  EXPECT_FALSE(core.party_of(cid));
}

TEST_F(PartiesTest, TheLeaderKicksAMemberByTag) {
  party(ann, bob);
  party(ann, cid);
  out.clear();
  core.request(bob, CliPartyReq::BAN, cid, out);  // not the leader
  EXPECT_TRUE(out.empty());
  core.request(ann, CliPartyReq::BAN, cid, out);
  ASSERT_NE(nullptr, last<SrvPartyReply>(cid));
  EXPECT_EQ(SrvPartyReply::BAN, last<SrvPartyReply>(cid)->get_type());
  EXPECT_EQ(cid, last<SrvPartyReply>(cid)->get_source());
  EXPECT_EQ(SrvPartyMember::REMOVE, last<SrvPartyMember>(bob)->get_count());
  EXPECT_EQ((std::vector<CharId>{ann, bob}), members(ann));
}

TEST_F(PartiesTest, TheLeaderHandsTheLeadOver) {
  party(ann, bob);
  party(ann, cid);
  out.clear();
  core.request(bob, CliPartyReq::CHANGE_OWNER, object(cid), out);  // not the leader
  EXPECT_TRUE(out.empty());
  core.request(ann, CliPartyReq::CHANGE_OWNER, object(cid), out);
  for (const auto who : {ann, bob, cid}) {
    ASSERT_NE(nullptr, last<SrvPartyReply>(who)) << who;
    EXPECT_EQ(SrvPartyReply::CHANGE_OWNER, last<SrvPartyReply>(who)->get_type());
    EXPECT_EQ(object(cid), last<SrvPartyReply>(who)->get_source());
    EXPECT_EQ(cid, last<IscParty>(who)->get_leader());
  }
  EXPECT_EQ(cid, members(ann).front());
}

TEST_F(PartiesTest, TheLeadersRuleAndExpByLevelWhenLevelsAreFarApart) {
  party(ann, bob);
  out.clear();
  core.set_rule(bob, Parties::item_in_order, out);
  EXPECT_TRUE(out.empty());
  core.set_rule(ann, Parties::item_in_order, out);
  for (const auto who : {ann, bob}) {
    ASSERT_NE(nullptr, last<SrvPartyRule>(who));
    EXPECT_EQ(Parties::item_in_order, last<SrvPartyRule>(who)->get_rule());
    EXPECT_EQ(Parties::item_in_order, last<IscParty>(who)->get_rule());
  }
  // Bob goes up ten levels: exp by level, whatever the leader chose.
  out.clear();
  core.set_level(bob, 20, out);
  ASSERT_NE(nullptr, last<SrvPartyRule>(ann));
  EXPECT_EQ(Parties::item_in_order | Parties::exp_per_player, last<SrvPartyRule>(ann)->get_rule());
  out.clear();
  core.set_rule(ann, 0, out);
  EXPECT_EQ(Parties::exp_per_player, core.party(*core.party_of(ann))->rule);
}

TEST_F(PartiesTest, PartyChatGoesToEveryMemberWithTheSendersObjectId) {
  core.chat(ann, "alone", out);
  EXPECT_TRUE(out.empty());
  party(ann, bob);
  out.clear();
  core.chat(bob, "hi", out);
  for (const auto who : {ann, bob}) {
    ASSERT_NE(nullptr, last<SrvPartyChat>(who));
    EXPECT_EQ(object(bob), last<SrvPartyChat>(who)->get_char_id());
    EXPECT_EQ("hi", last<SrvPartyChat>(who)->get_message());
  }
}

TEST_F(PartiesTest, AMemberGoneIsKeptAndTheLeadPassesToTheNextOnline) {
  party(ann, bob);
  party(ann, cid);
  out.clear();
  core.offline(bob, out);
  for (const auto who : {ann, cid}) {
    ASSERT_NE(nullptr, last<SrvPartyReply>(who));
    EXPECT_EQ(SrvPartyReply::DISCONNECT, last<SrvPartyReply>(who)->get_type());
    EXPECT_EQ(bob, last<SrvPartyReply>(who)->get_source());
  }
  EXPECT_EQ(3u, members(ann).size());

  out.clear();
  core.offline(ann, out);
  ASSERT_NE(nullptr, last<SrvPartyReply>(cid));
  EXPECT_EQ(SrvPartyReply::CHANGE_OWNER_AND_LEAVE, last<SrvPartyReply>(cid)->get_type());
  EXPECT_EQ(object(cid), last<SrvPartyReply>(cid)->get_source());
  EXPECT_EQ(cid, members(cid).front());

  // Back: told it rejoined, the party's level and the others (who is gone
  // has no object id).
  out.clear();
  core.enter(bob, {"Bob", 10, map, 205, true}, true, out);
  ASSERT_NE(nullptr, last<SrvPartyReply>(bob));
  EXPECT_EQ(SrvPartyReply::REJOIN, last<SrvPartyReply>(bob)->get_type());
  ASSERT_NE(nullptr, last<SrvPartyLevelexp>(bob));
  const auto* list = last<SrvPartyMember>(bob);
  ASSERT_NE(nullptr, list);
  ASSERT_EQ(2u, list->get_members().size());
  EXPECT_EQ(cid, list->get_members(0).get_tag());
  EXPECT_EQ(ann, list->get_members(1).get_tag());
  EXPECT_EQ(0, list->get_members(1).get_id());
  ASSERT_NE(nullptr, last<IscParty>(bob));
}

TEST_F(PartiesTest, ALeaderGoneWithNobodyOnlineEndsTheParty) {
  party(ann, bob);
  core.offline(bob, out);
  out.clear();
  core.offline(ann, out);
  EXPECT_FALSE(core.party_of(ann));
  EXPECT_FALSE(core.party_of(bob));
  core.enter(bob, {"Bob", 10, map, 205, true}, true, out);
  EXPECT_TRUE(sent<SrvPartyReply>(bob).empty());
}

TEST_F(PartiesTest, AMemberOnAnotherMapHasItsNewMapTold) {
  party(ann, bob);
  out.clear();
  core.enter(bob, {"Bob", 10, 2, 300, true}, false, out);
  ASSERT_NE(nullptr, last<IscParty>(bob));
  EXPECT_EQ(*core.party_of(ann), last<IscParty>(bob)->get_party());
  EXPECT_TRUE(sent<SrvPartyMember>(bob).empty());
  // Invites name someone on the inviter's map.
  out.clear();
  core.request(cid, CliPartyReq::CREATE, 300, out);
  EXPECT_EQ(SrvPartyReply::NOT_FOUND, last<SrvPartyReply>(cid)->get_type());
}

TEST(PartyRules, TheRuleBitsAreTheClients) {
  EXPECT_EQ(Parties::exp_per_player, CliPartyRule::EXP_PER_PLAYER);
  EXPECT_EQ(Parties::item_in_order, CliPartyRule::ITEM_IN_ORDER);
}

TEST_F(PartiesTest, TheMapsKnowTheMembersAverageLevel) {
  party(ann, bob);
  EXPECT_EQ(10, last<IscParty>(ann)->get_average_level());
  out.clear();
  core.set_level(bob, 14, out);
  ASSERT_NE(nullptr, last<IscParty>(ann));
  EXPECT_EQ(12, last<IscParty>(ann)->get_average_level());
}
