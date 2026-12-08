#include "gtest/gtest.h"

#include "clan_packets.h"
#include "clans_fixture.h"

#include <limits>

// A clan's level, score, money, skills and its members' contributions:
// changed by quests on the maps, saved, told to
// the members' clients (INFO) and to their maps (the clan shown).

namespace {
using Kind = Change::Kind;

class ClanStandingTest : public ClansTest {
 protected:
  void SetUp() override { with(wolves({member(1, "Ann", Rank::master), member(2, "Bea", Rank::junior)}), {{9, "Cid"}}); }
  const Out& adjust(CharId who, Change change, uint32_t at = 1'000) {
    out = {};
    core.adjust(who, at, change, out);
    return out;
  }
  const Effect* vars() const {
    for (const auto& e : out.effects) {
      if (e.kind == Effect::Kind::Vars) return &e;
    }
    return nullptr;
  }
  std::optional<SrvClanCommand::MyClan> info(CharId who) const {
    const auto* p = first(who, Result::INFO);
    return p ? std::optional{p->get_clan()} : std::nullopt;
  }
};
}  // namespace

TEST_F(ClanStandingTest, ScoreGoesUpIsSavedAndEveryMemberHears) {
  adjust(2, {.kind = Kind::Score, .op = Op::Add, .value = 50});
  ASSERT_NE(nullptr, vars());
  EXPECT_EQ(7u, vars()->clan);
  EXPECT_EQ(1, vars()->level);
  EXPECT_EQ(50, vars()->score);
  for (const CharId who : {1u, 2u}) {
    ASSERT_TRUE(info(who));
    EXPECT_EQ(50, info(who)->get_score());
    EXPECT_EQ(2, info(who)->get_member_count());
    ASSERT_TRUE(shown(who) && *shown(who));
    EXPECT_EQ(50, (*shown(who))->score);
  }
  // Each one's own rank in what it is told.
  EXPECT_EQ(SrvClanCommand::MASTER, info(1)->get_id().get_rank());
  EXPECT_EQ(SrvClanCommand::JUNIOR, info(2)->get_id().get_rank());

  adjust(2, {.kind = Kind::Score, .op = Op::Sub, .value = 20});
  EXPECT_EQ(30, vars()->score);
  adjust(2, {.kind = Kind::Score, .op = Op::Set, .value = 7});
  EXPECT_EQ(7, vars()->score);
  // Not in a clan: nothing.
  adjust(9, {.kind = Kind::Score, .op = Op::Add, .value = 5});
  EXPECT_TRUE(out.effects.empty() && out.sends.empty() && out.shown.empty());
}

TEST_F(ClanStandingTest, MoneyIsTheMastersToChange) {
  adjust(2, {.kind = Kind::Money, .op = Op::Add, .value = 100});
  EXPECT_TRUE(out.effects.empty() && out.sends.empty());
  adjust(1, {.kind = Kind::Money, .op = Op::Add, .value = 5'000'000'000});
  EXPECT_EQ(5'000'000'000, vars()->money);
}

// Past what each keeps, it stops at the edge rather than wrapping round.
TEST_F(ClanStandingTest, ChangesStopAtTheEdgeOfTheirType) {
  constexpr auto most = std::numeric_limits<int64_t>::max(), least = std::numeric_limits<int64_t>::min();
  const auto money = [&](Op op, int64_t value) {
    adjust(1, {.kind = Kind::Money, .op = op, .value = value});
    return vars() ? vars()->money : -1;
  };
  money(Op::Set, most - 1);
  EXPECT_EQ(most, money(Op::Add, 5));
  money(Op::Set, least + 1);
  EXPECT_EQ(least, money(Op::Sub, 5));
  money(Op::Set, 10);
  EXPECT_EQ(most, money(Op::Sub, least));
  money(Op::Set, -10);
  EXPECT_EQ(least, money(Op::Add, least));

  adjust(2, {.kind = Kind::Score, .op = Op::Add, .value = 3'000'000'000});
  ASSERT_NE(nullptr, vars());
  EXPECT_EQ(std::numeric_limits<int32_t>::max(), vars()->score);
  adjust(2, {.kind = Kind::Score, .op = Op::Sub, .value = most});
  ASSERT_NE(nullptr, vars());
  EXPECT_EQ(std::numeric_limits<int32_t>::min(), vars()->score);
}

TEST_F(ClanStandingTest, ALevelGoesUpOneAtATimeToSeven) {
  for (uint8_t level = 2; level <= 7; ++level) {
    adjust(2, {.kind = Kind::Level});
    EXPECT_EQ(level, vars()->level);
  }
  adjust(2, {.kind = Kind::Level});  // at seven already: nothing to save
  EXPECT_TRUE(out.effects.empty());
}

TEST_F(ClanStandingTest, AContributionIsTheMembersOwn) {
  adjust(2, {.kind = Kind::Contribution, .op = Op::Add, .value = 12});
  ASSERT_EQ(1u, out.effects.size());
  EXPECT_EQ(Effect::Kind::Contribution, out.effects[0].kind);
  EXPECT_EQ(2u, out.effects[0].who);
  EXPECT_EQ(12, out.effects[0].contribution);
  EXPECT_EQ(12, info(2)->get_contribution());
  EXPECT_EQ(0, info(1)->get_contribution());
  EXPECT_EQ(12, (*shown(2))->contribution);
}

TEST_F(ClanStandingTest, SkillsFillTheFreeSlotsOnceEachAndCanBeTakenAway) {
  adjust(2, {.kind = Kind::SkillAdd, .skill = 3431});
  ASSERT_EQ(1u, vars()->skills.size());
  EXPECT_EQ(3431, vars()->skills[0].id);
  EXPECT_EQ(3431, info(2)->get_skills()[0].get_id());
  adjust(2, {.kind = Kind::SkillAdd, .skill = 3431});  // held already
  EXPECT_TRUE(out.effects.empty() && out.sends.empty());
  adjust(1, {.kind = Kind::SkillRemove, .skill = 3431});
  EXPECT_TRUE(vars()->skills.empty());
  for (int16_t skill = 1; skill <= 20; ++skill) adjust(1, {.kind = Kind::SkillAdd, .skill = skill});
  adjust(1, {.kind = Kind::SkillAdd, .skill = 99});  // twenty at most
  EXPECT_TRUE(out.effects.empty());
}

TEST_F(ClanStandingTest, AnExpiredSkillIsDroppedWhenTheClanNextChanges) {
  adjust(1, {.kind = Kind::SkillAdd, .skill = 5, .expires = 500}, 100);
  adjust(1, {.kind = Kind::Score, .op = Op::Add, .value = 1}, 600);
  EXPECT_TRUE(vars()->skills.empty());
}

TEST_F(ClanStandingTest, AMemberComingOrGoingChangesEveryonesCount) {
  core.invite(1, "Cid", out);
  out = {};
  core.answer(9, "Ann", true, out);
  for (const CharId who : {1u, 2u, 9u}) {
    ASSERT_TRUE(shown(who) && *shown(who));
    EXPECT_EQ(3, (*shown(who))->members);
  }
  out = {};
  core.quit(9, out);
  EXPECT_EQ(2, (*shown(1))->members);
  ASSERT_TRUE(shown(9));
  EXPECT_FALSE(*shown(9));
}

TEST(ClanShown, TheMapIsToldTheClanAndWhatQuestsAsk) {
  const Shown none{.who = 1};
  EXPECT_EQ(0u, Packets::shown(none).get_clan().get_id().get_id());
  Shown shown{.who = 1, .tag = Tag{7, 1, 2, 3, Rank::veteran, "Wolves", 50, 900, 4, 12, {{3431, 77}}}};
  const auto p = Packets::shown(shown);
  EXPECT_EQ(7u, p.get_clan().get_id().get_id());
  EXPECT_EQ(IscClan::VETERAN, p.get_clan().get_id().get_rank());
  EXPECT_EQ("Wolves", p.get_name());
  EXPECT_EQ(50, p.get_clan().get_score());
  EXPECT_EQ(900, p.get_clan().get_money());
  EXPECT_EQ(4, p.get_clan().get_member_count());
  EXPECT_EQ(12, p.get_clan().get_contribution());
  EXPECT_EQ(3431, p.get_clan().get_skills(0).get_id());
  EXPECT_EQ(77u, p.get_clan().get_skills(0).get_expires());
  EXPECT_EQ(0, p.get_refund());
}

TEST(ClanAdjust, AMapsAskIsAChange) {
  using RoseCommon::Packet::IscClanAdjust;
  auto money = IscClanAdjust::create(IscClanAdjust::MONEY);
  money.set_op(IscClanAdjust::SUB).set_value(5'000'000'000);
  const auto m = Packets::change(money);
  EXPECT_EQ(Change::Kind::Money, m.kind);
  EXPECT_EQ(Op::Sub, m.op);
  EXPECT_EQ(5'000'000'000, m.value);
  auto skill = IscClanAdjust::create(IscClanAdjust::SKILL_ADD);
  skill.set_skill(3431).set_expires(77);
  const auto s = Packets::change(skill);
  EXPECT_EQ(Change::Kind::SkillAdd, s.kind);
  EXPECT_EQ(3431, s.skill);
  EXPECT_EQ(77u, s.expires);
  EXPECT_EQ(Change::Kind::Level, Packets::change(IscClanAdjust::create(IscClanAdjust::LEVEL)).kind);
  EXPECT_EQ(Change::Kind::SkillRemove, Packets::change(IscClanAdjust::create(IscClanAdjust::SKILL_REMOVE)).kind);
}
