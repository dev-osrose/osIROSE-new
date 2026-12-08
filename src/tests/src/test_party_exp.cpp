#include "gtest/gtest.h"

#include "combat/experience.h"
#include "components/combat.h"
#include "components/level.h"
#include "components/life.h"
#include "components/magic.h"
#include "components/mob.h"
#include "components/party.h"
#include "components/position.h"
#include "kit/test_kit.h"
#include "map/party.h"
#include "map/party_exp.h"
#include "packetfactory.h"
#include "srv_party_levelexp.h"
#include "isc_party.h"

// A kill's exp shared among the party (CParty::AddEXP): the exp of a
// party's hitters pooled and shared among its members within 5000 of the
// monster when more than one is, equally or by level; a new party level
// fills its living members up (CParty::LevelUP).

using namespace RoseCommon::Packet;

TEST(PartyExp, SharedEquallyByThePartysLevelAndHowManyShare) {
  // 100 x (1 + 101) / (2 x 4 + 1) / 20
  EXPECT_EQ((std::vector<uint64_t>{56, 56}), Party::exp_shares(100, 1, 0, 11, {10, 12}));
}

TEST(PartyExp, SharedByLevelAroundTheAverage) {
  // 100 x 102 x (level + 35 - 11) / 9 / 700; none below nothing
  EXPECT_EQ((std::vector<uint64_t>{55, 58}), Party::exp_shares(100, 1, Party::exp_by_level, 11, {10, 12}));
  EXPECT_EQ((std::vector<uint64_t>{0, 56}), Party::exp_shares(100, 1, Party::exp_by_level, 60, {1, 60}));
}

namespace {
class PartyKillShareTest : public ::testing::Test {
 protected:
  void SetUp() override {
    es = TestKit::entity_system();
    me = TestKit::character(*es, 10);
    other = TestKit::character(*es, 11);
    for (const auto e : {me, other}) {
      registry().emplace<Component::Party>(
          e, Component::Party{7, 10, 0, 1, 0, 10, {{10, "Player10"}, {11, "Player11"}}});
    }
  }
  Registry& registry() { return es->registry(); }
  uint64_t xp(Entity e) { return registry().get<Component::Level>(e).xp; }
  // A level 12 monster with 30 HP, at the players' spot, hit by `hitter`.
  Entity monster(Entity hitter) {
    const auto entity = registry().create();
    Component::BasicInfo info{};
    info.id = 500;
    registry().emplace<Component::BasicInfo>(entity, info);
    registry().emplace<Component::Mob>(entity);
    registry().emplace<Component::Level>(entity).level = 12;
    registry().emplace<Component::Life>(entity, 0, 30);
    registry().emplace<Component::Position>(entity, 520000.f, 520000.f, uint16_t{0}, uint16_t{1}, uint16_t{1});
    registry().emplace<Component::Combat>(entity).damage_log_.emplace_back(
        0, registry().get<Component::BasicInfo>(hitter).id, 30);
    return entity;
  }

  std::unique_ptr<EntitySystem> es;
  Entity me = entt::null;
  Entity other = entt::null;
};
}  // namespace

TEST_F(PartyKillShareTest, MembersNearTheKillShareItsExp) {
  const auto mob = monster(me);
  Battle::share_kill_exp(*es, mob, 100);
  EXPECT_LT(0u, xp(me));
  EXPECT_EQ(xp(me), xp(other));  // the one that did not hit too
}

TEST_F(PartyKillShareTest, AloneNearTheKillTheHitterEarnsItsOwn) {
  registry().get<Component::Position>(other).x += 6000;
  const auto mob = monster(me);
  Battle::share_kill_exp(*es, mob, 100);
  EXPECT_EQ(0u, xp(other));
  registry().remove<Component::Party>(me);
  const auto alone = xp(me);
  registry().get<Component::Level>(me).xp = 0;
  Battle::share_kill_exp(*es, monster(me), 100);
  EXPECT_EQ(alone, xp(me));
}

TEST_F(PartyKillShareTest, ANewPartyLevelFillsTheLivingMembersUp) {
  registry().get<Component::Life>(me).hp = 60;
  registry().get<Component::Magic>(me).mp = 5;
  registry().get<Component::Life>(other).hp = 0;
  const auto level = [](uint8_t level) {
    std::vector<IscParty::Member> rows(2);
    rows[0].set_char_id(10).set_name("Player10");
    rows[1].set_char_id(11).set_name("Player11");
    return IscParty::create(7, 10, 0, level, 292, 10, rows);
  };
  Party::isc_party(*es, me, level(1));  // the same level: nothing
  EXPECT_EQ(60, registry().get<Component::Life>(me).hp);
  Party::isc_party(*es, me, level(2));
  Party::isc_party(*es, other, level(2));
  EXPECT_EQ(100, registry().get<Component::Life>(me).hp);
  EXPECT_EQ(50, registry().get<Component::Magic>(me).mp);
  EXPECT_EQ(0, registry().get<Component::Life>(other).hp);
  EXPECT_EQ(2, registry().get<Component::Party>(me).level);
}

// PAKWC_PARTY_LEVELEXP is a server packet a client can send its map too:
// only the character server's ISC_PARTY fills anyone up.
TEST_F(PartyKillShareTest, AClientsOwnLevelUpPacketFillsNothing) {
  RoseCommon::register_send_packets();
  registry().get<Component::Life>(me).hp = 60;
  SrvPartyLevelexp::PartyExpData exp;
  exp.set_level_up(1);
  std::vector<uint8_t> buffer;
  SrvPartyLevelexp::create(2, exp).write_to_vector(buffer);
  es->dispatch_packet(me, RoseCommon::fetchPacket<true>(buffer.data()));
  es->add_task([](EntitySystem& self) { self.stop(); });
  es->run();
  EXPECT_EQ(60, registry().get<Component::Life>(me).hp);
}
