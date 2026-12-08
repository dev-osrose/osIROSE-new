#include "gtest/gtest.h"

#include "parties_kit.h"
#include "isc_party.h"
#include "srv_party_levelexp.h"

// A party's own exp (CParty::AddEXP): a kill its leader made near the
// monster, told by the map with the map's party exp factors A and B, grows
// it by (d + A)(d + A + 1) B / 10 + 2 for a monster d levels above the
// members' average, less (level / 2 + members) for every 10 s since the
// last kill; enough of it is a new party level.

using namespace PartiesKit;
using namespace std::chrono_literals;

namespace {
class PartyKillTest : public PartiesTest {
 protected:
  void SetUp() override {
    PartiesTest::SetUp();
    party(ann, bob);
    out.clear();
  }
  const Parties::Party& the_party() const { return *core.party(*core.party_of(ann)); }
};
}  // namespace

TEST_F(PartyKillTest, AKillAboveTheAverageGrowsThePartysExp) {
  core.kill(ann, 12, 2, 10, now, out);  // d = 2: 4 x 5 x 10 / 10 + 2
  EXPECT_EQ(22u, the_party().exp);
  for (const auto to : {ann, bob}) {
    const auto* told = last<SrvPartyLevelexp>(to);
    ASSERT_NE(nullptr, told);
    EXPECT_EQ(1, told->get_level());
    EXPECT_EQ(22u, told->get_exp_data().get_exp());
    EXPECT_EQ(0u, told->get_exp_data().get_level_up());
  }
}

TEST_F(PartyKillTest, TheExpWanesBetweenKills) {
  core.kill(ann, 12, 2, 10, now, out);
  core.kill(ann, 10, 2, 10, now + 10s, out);  // less (0 + 2) for 10 s; plus 2 x 3 x 10 / 10 + 2
  EXPECT_EQ(28u, the_party().exp);
  out.clear();
  core.kill(ann, 5, 2, 10, now + 30s, out);  // below the average: only less
  EXPECT_EQ(24u, the_party().exp);
  EXPECT_NE(nullptr, last<SrvPartyLevelexp>(bob));
}

TEST_F(PartyKillTest, NothingChangedTellsNobody) {
  core.kill(ann, 5, 2, 10, now, out);
  EXPECT_EQ(0u, the_party().exp);
  EXPECT_EQ(nullptr, last<SrvPartyLevelexp>(ann));
}

TEST_F(PartyKillTest, EnoughIsANewPartyLevel) {
  core.kill(ann, 10, 30, 10, now, out);  // 30 x 31 + 2 = 932, 640 to level 2
  EXPECT_EQ(2, the_party().level);
  EXPECT_EQ(292u, the_party().exp);
  const auto* told = last<SrvPartyLevelexp>(bob);
  ASSERT_NE(nullptr, told);
  EXPECT_EQ(2, told->get_level());
  EXPECT_EQ(1u, told->get_exp_data().get_level_up());
  ASSERT_NE(nullptr, last<IscParty>(bob));
  EXPECT_EQ(2, last<IscParty>(bob)->get_level());
}

TEST_F(PartyKillTest, OnlyALeadersKillCounts) {
  core.kill(bob, 12, 2, 10, now, out);
  EXPECT_EQ(0u, the_party().exp);
  core.kill(cid, 12, 2, 10, now, out);  // in no party
  EXPECT_TRUE(out.empty());
}
