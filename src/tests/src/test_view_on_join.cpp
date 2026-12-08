#include "gtest/gtest.h"

#include "kit/test_kit.h"
#include "outbox.h"
#include "srv_remove_object.h"

#include <algorithm>
#include <vector>

// A player comes into others' view once, when its client
// asks for the map (PAKCS_CHANGE_MAP_REQ, enter_view), as the original's
// join-zone does. Loading in, or a teleport on the same map, announced it a
// first time and the map request a second: its neighbors' clients failed
// to load the same model twice.

namespace {
bool sees(EntitySystem& es, Entity who, Entity what) {
  const auto near = es.get_nearby(who);
  return std::find(near.begin(), near.end(), what) != near.end();
}

// The ids `to` is told to remove.
std::vector<uint16_t> removed_for(EntitySystem& es, Entity to) {
  std::vector<uint16_t> ids;
  for (const auto& m : es.registry().ctx<Outbox>().messages) {
    const auto* p = dynamic_cast<const RoseCommon::Packet::SrvRemoveObject*>(m.packet.get());
    if (p && m.to == Outbox::To::Entity && m.entity == to) ids.push_back(p->get_id());
  }
  return ids;
}

struct ViewOnJoin : ::testing::Test {
  std::unique_ptr<EntitySystem> es = TestKit::entity_system();
  Entity ann = TestKit::character(*es, 10);
  Entity bob = TestKit::character(*es, 11, 520500, 520000);  // 5 m east
  const Component::Position& at(Entity e) { return es->get_component<Component::Position>(e); }
};
}  // namespace

TEST_F(ViewOnJoin, ATeleportOnTheSameMapTakesThePlayerOutOfViewAndTellsWhoSawIt) {
  ASSERT_TRUE(sees(*es, ann, bob));
  es->teleport_entity(bob, 521000, 520000, 1);  // 5 m on: still in view of Ann
  EXPECT_FALSE(sees(*es, ann, bob));
  EXPECT_EQ(std::vector<uint16_t>{11}, removed_for(*es, ann));
  EXPECT_EQ(521000, at(bob).x);
}

TEST_F(ViewOnJoin, AMoveOutOfViewStaysOutOfView) {
  es->teleport_entity(bob, 521000, 520000, 1);
  es->update_position(bob, 521100, 520000);  // a click before its map request
  EXPECT_FALSE(sees(*es, ann, bob));
  EXPECT_EQ(521100, at(bob).x);
}

TEST_F(ViewOnJoin, TheMapRequestBringsItBackOnce) {
  es->teleport_entity(bob, 521000, 520000, 1);
  EXPECT_TRUE(es->enter_view(bob));
  EXPECT_TRUE(sees(*es, ann, bob));
  EXPECT_TRUE(sees(*es, bob, ann));
  EXPECT_FALSE(es->enter_view(bob));  // asked again: nothing new to announce
}

TEST_F(ViewOnJoin, ALoadingPlayerIsInNobodysViewUntilItsMapRequest) {
  es->out_of_view(bob);  // loaded, its client not on the map yet
  EXPECT_FALSE(sees(*es, ann, bob));
  es->update_position(ann, 520400, 520000);  // walking up to it announces nothing
  EXPECT_FALSE(sees(*es, ann, bob));
  EXPECT_TRUE(removed_for(*es, ann).empty());
  EXPECT_TRUE(es->enter_view(bob));
  EXPECT_TRUE(sees(*es, ann, bob));
}

// The #46 run: after a same-map teleport its client dropped the NPCs around
// it and got them back under new indexes, once with a second, unnamed copy.
TEST_F(ViewOnJoin, NpcsAroundAreInViewOnceAfterTheTeleportAndItsMapRequest) {
  const Entity lena = es->create_npc(0, 1014, 1, 5207, 5200, 0, 0);  // 2 m from the landing
  es->teleport_entity(bob, 520500, 520000, 1);
  EXPECT_FALSE(sees(*es, lena, bob));
  EXPECT_EQ(1u, removed_for(*es, ann).size());  // to Ann only: an NPC has no client
  EXPECT_TRUE(es->enter_view(bob));
  EXPECT_TRUE(sees(*es, bob, lena));
  EXPECT_TRUE(sees(*es, lena, bob));
}
