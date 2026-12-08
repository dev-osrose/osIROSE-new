#include "gtest/gtest.h"

#include "clan_mark.h"
#include "clan_mark_samples.h"
#include "clans_fixture.h"
#include "srv_clan_icon_reply.h"
#include "srv_clan_icon_timestamp.h"

// Marks: a master uploads one (the database
// decides the cooldown), anyone may ask for a clan's (so many at a time),
// members ask when it was uploaded.

namespace {
using Reply = SrvClanIconReply;
using Stamp = SrvClanIconTimestamp;

class ClanMarksTest : public ClansTest {
 protected:
  void SetUp() override { with(wolves(), {{9, "Dan"}}); }
  // An upload as the database is asked for it, and what the core made of it.
  Effect upload(CharId by, std::vector<uint8_t> data) {
    out = {};
    core.set_mark(by, std::move(data), out);
    return out.effects.empty() ? Effect{} : out.effects.front();
  }
};
}  // namespace

TEST_F(ClanMarksTest, OnlyTheMasterSetsAMarkAndTheDatabaseIsAskedFirst) {
  const auto bmp = ClanMarkSamples::bmp();
  const auto mark = ClanMarkSamples::gzip(bmp);
  const auto set = upload(1, mark);
  EXPECT_EQ(Effect::Kind::Mark, set.kind);
  EXPECT_EQ(7u, set.clan);
  EXPECT_EQ(ClanMark::crc16(bmp), set.mark_center);  // the BMP's, whatever the client said
  EXPECT_EQ(mark, set.data);
  EXPECT_TRUE(out.sends.empty() && out.shown.empty());  // nothing until the database says

  auto big = mark;
  big.resize(ClanMark::upload_max + 1, 0);
  // Not the master, not in a clan, empty, too big, not a mark.
  for (const auto& [by, data] : std::vector<std::pair<CharId, std::vector<uint8_t>>>{
           {2, mark}, {9, mark}, {1, {}}, {1, big}, {1, {1, 2, 3}}, {1, ClanMarkSamples::gzip("\x89PNG")}, {1, bmp}}) {
    upload(by, data);
    EXPECT_TRUE(out.effects.empty() && out.sends.empty());
  }
}

TEST_F(ClanMarksTest, ANewMarkGoesToTheMembersBeforeTheirNewTag) {
  const auto set = upload(1, ClanMarkSamples::gzip(ClanMarkSamples::bmp()));
  out = {};
  core.marked(set, Marking::Set, 1'000'000'000, out);  // 2001-09-09 01:46:40 UTC
  for (const CharId who : {1u, 2u, 3u}) {
    ASSERT_EQ(1u, told<Reply>(who).size());
    EXPECT_EQ(7u, told<Reply>(who)[0]->get_id());
    EXPECT_EQ(set.mark_center, told<Reply>(who)[0]->get_crc());
    EXPECT_EQ(set.data, told<Reply>(who)[0]->get_data());
    ASSERT_TRUE(shown(who) && *shown(who));
    EXPECT_EQ(0, (*shown(who))->mark_back);
    EXPECT_EQ(set.mark_center, (*shown(who))->mark_center);
  }
  EXPECT_TRUE(told<Reply>(9).empty());
  EXPECT_EQ(0, std::as_const(core).clan_of(1)->mark_back);

  out = {};
  core.mark_time(2, out);
  ASSERT_EQ(1u, told<Stamp>(2).size());
  const auto* at = told<Stamp>(2)[0];
  EXPECT_EQ(2001, at->get_year());
  EXPECT_EQ(9, at->get_month());
  EXPECT_EQ(9, at->get_day());
  EXPECT_EQ(1, at->get_hour());
  EXPECT_EQ(46, at->get_min());
  EXPECT_EQ(40, at->get_sec());
}

TEST_F(ClanMarksTest, ARefusedMarkIsToldToItsUploaderOnly) {
  const auto set = upload(1, ClanMarkSamples::gzip(ClanMarkSamples::bmp()));
  out = {};
  core.marked(set, Marking::TooSoon, 0, out);
  ASSERT_EQ(1u, told<Reply>(1).size());
  EXPECT_EQ(0u, told<Reply>(1)[0]->get_id());
  EXPECT_EQ(Reply::TOO_MANY_UPDATES, told<Reply>(1)[0]->get_crc());
  EXPECT_TRUE(told<Reply>(2).empty());
  EXPECT_TRUE(out.shown.empty());
  out = {};
  core.marked(set, Marking::Failed, 0, out);
  EXPECT_EQ(Reply::DB_ERROR, told<Reply>(1)[0]->get_crc());

  out = {};
  core.mark_time(1, out);  // never uploaded
  ASSERT_EQ(1u, told<Stamp>(1).size());
  EXPECT_EQ(0, told<Stamp>(1)[0]->get_year());
}

TEST_F(ClanMarksTest, AnyoneMayAskForAClansMarkSoManyAtATime) {
  const auto now = Clock::now();
  core.ask_mark(9, 7, now, out);
  ASSERT_EQ(1u, out.effects.size());
  EXPECT_EQ(Effect::Kind::MarkFor, out.effects[0].kind);
  EXPECT_EQ(9u, out.effects[0].who);
  EXPECT_EQ(7u, out.effects[0].clan);

  const auto bmp = ClanMarkSamples::bmp();
  const auto mark = ClanMarkSamples::gzip(bmp);
  out = {};
  core.mark_found(9, 7, mark, out);
  ASSERT_EQ(1u, told<Reply>(9).size());
  EXPECT_EQ(ClanMark::crc16(bmp), told<Reply>(9)[0]->get_crc());
  // One kept that is no mark, or none: nothing (an id-0 answer opens an error box).
  out = {};
  core.mark_found(9, 7, std::vector<uint8_t>{4, 5}, out);
  core.mark_found(9, 7, std::nullopt, out);
  EXPECT_TRUE(out.sends.empty());

  // A town's worth at once, then two a second.
  out = {};
  for (int i = 1; i < 30; ++i) core.ask_mark(9, 7, now, out);
  EXPECT_EQ(29u, out.effects.size());
  core.ask_mark(9, 7, now, out);
  EXPECT_EQ(29u, out.effects.size());
  core.ask_mark(9, 7, now + std::chrono::seconds(1), out);
  core.ask_mark(9, 7, now + std::chrono::seconds(1), out);
  core.ask_mark(9, 7, now + std::chrono::seconds(1), out);
  EXPECT_EQ(31u, out.effects.size());

  // Gone offline meanwhile: nothing.
  core.offline(9, out);
  out = {};
  core.mark_found(9, 7, mark, out);
  core.ask_mark(9, 7, now + std::chrono::hours(1), out);
  EXPECT_TRUE(out.sends.empty() && out.effects.empty());
}

TEST_F(ClanMarksTest, OnlyAMemberIsToldWhenTheMarkWasUploaded) {
  core.mark_time(9, out);
  EXPECT_TRUE(out.sends.empty());
}
