#include "gtest/gtest.h"

#include "pk.h"
#include "kit/test_kit.h"

#include "cli_attack.h"
#include "cli_hp_req.h"
#include "cli_mouse_cmd.h"
#include "cli_party_req.h"
#include "combat/combat.h"
#include "components/destination.h"
#include "components/target.h"
#include "map/party.h"
#include "mouse/mouse_cmd.h"
#include "pk.h"
#include "srv_hp_reply.h"
#include "srv_party_reply.h"
#include "srv_stop.h"

// Requests naming an object act only on what the player's client can see:
// on its map and within view (10 cells of 10 m around it).

namespace {
constexpr float here = 520000;
constexpr float far_off = here + 150000;  // 150 m: out of view

struct World {
  std::unique_ptr<EntitySystem> es = TestKit::entity_system();
  Entity player = TestKit::character(*es, 1, here, here);
  Entity near = TestKit::character(*es, 2, here + 500, here);
  Entity far = TestKit::character(*es, 3, far_off, here);
  // Fair game: PK on, and the near one on a rival team.
  World() {
    es->registry().set<Pk::Flag>(uint16_t{1}, true);
    es->get_component<Component::BasicInfo>(near).teamId = 102;
  }

  std::vector<Outbox::Message>& sent() { return es->registry().ctx<Outbox>().messages; }

  template <typename Packet>
  const Packet* sent_to_player() {
    for (const auto& m : sent()) {
      if (m.entity != player || m.to == Outbox::To::NearbyExceptMe) continue;
      if (const auto* p = dynamic_cast<const Packet*>(m.packet.get())) return p;
    }
    return nullptr;
  }
};
}  // namespace

TEST(IdsInView, OnlyObjectsOnTheMapAndInViewAreFound) {
  World w;
  EXPECT_EQ(w.near, w.es->get_entity_in_view(w.player, 2));
  EXPECT_EQ(Entity{entt::null}, w.es->get_entity_in_view(w.player, 3));    // out of view
  EXPECT_EQ(Entity{entt::null}, w.es->get_entity_in_view(w.player, 999));  // nothing
  w.es->get_component<Component::Position>(w.near).map = 2;
  EXPECT_EQ(Entity{entt::null}, w.es->get_entity_in_view(w.player, 2));    // another map
}

TEST(IdsInView, AnAttackOutOfViewIsRefusedWithAStop) {
  World w;
  Combat::attack(*w.es, w.player, RoseCommon::Packet::CliAttack::create(3));

  EXPECT_FALSE(w.es->has_component<Component::Target>(w.player));
  const auto* stop = w.sent_to_player<RoseCommon::Packet::SrvStop>();
  ASSERT_NE(nullptr, stop);
  EXPECT_EQ(1, stop->get_char_id());
  EXPECT_EQ(here, stop->get_x());
}

TEST(IdsInView, ARefusedAttackStopsTheWalkToo) {
  World w;
  Combat::attack(*w.es, w.player, RoseCommon::Packet::CliAttack::create(2));  // walking up to it
  ASSERT_TRUE(w.es->has_component<Component::Target>(w.player));
  w.sent().clear();

  Combat::attack(*w.es, w.player, RoseCommon::Packet::CliAttack::create(999));

  EXPECT_FALSE(w.es->has_component<Component::Target>(w.player));
  EXPECT_FALSE(w.es->has_component<Component::Destination>(w.player));
  ASSERT_EQ(1u, w.sent().size());
  EXPECT_EQ(Outbox::To::Nearby, w.sent().front().to);  // those who saw it walk see it stop
}

TEST(IdsInView, AnAttackInViewIsTaken) {
  World w;
  Combat::attack(*w.es, w.player, RoseCommon::Packet::CliAttack::create(2));
  EXPECT_TRUE(w.es->has_component<Component::Target>(w.player));
  EXPECT_EQ(nullptr, w.sent_to_player<RoseCommon::Packet::SrvStop>());
}

TEST(IdsInView, HealthOnlyOfWhatIsInView) {
  World w;
  Combat::hp_request(*w.es, w.player, RoseCommon::Packet::CliHpReq::create(3));
  EXPECT_EQ(nullptr, w.sent_to_player<RoseCommon::Packet::SrvHpReply>());
  Combat::hp_request(*w.es, w.player, RoseCommon::Packet::CliHpReq::create(2));
  const auto* hp = w.sent_to_player<RoseCommon::Packet::SrvHpReply>();
  ASSERT_NE(nullptr, hp);
  EXPECT_EQ(100, hp->get_hp());
}

TEST(IdsInView, AClickOnSomethingOutOfViewTargetsNothing) {
  World w;
  Mouse::mouse_cmd(*w.es, w.player, RoseCommon::Packet::CliMouseCmd::create(3, here + 100, here, 0));
  EXPECT_FALSE(w.es->has_component<Component::Target>(w.player));
  EXPECT_TRUE(w.es->has_component<Component::Destination>(w.player));  // the walk still goes
}

TEST(IdsInView, APartyInviteOnlyToSomeoneInView) {
  World w;
  Party::request(*w.es, w.player, RoseCommon::Packet::CliPartyReq::create(RoseCommon::Packet::CliPartyReq::CREATE, 3));
  const auto* reply = w.sent_to_player<RoseCommon::Packet::SrvPartyReply>();
  ASSERT_NE(nullptr, reply);
  EXPECT_EQ(RoseCommon::Packet::SrvPartyReply::NOT_FOUND, reply->get_type());
  w.sent().clear();

  Party::request(*w.es, w.player, RoseCommon::Packet::CliPartyReq::create(RoseCommon::Packet::CliPartyReq::CREATE, 2));
  EXPECT_EQ(nullptr, w.sent_to_player<RoseCommon::Packet::SrvPartyReply>());  // on to char
}
