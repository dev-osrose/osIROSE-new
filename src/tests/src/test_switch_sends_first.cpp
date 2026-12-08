#include "gtest/gtest.h"

#include "kit/test_kit.h"
#include "outbox.h"
#include "srv_quest_data_reply.h"

// A teleport to another map switches the client to SWITCHING, and from then
// on its map client drops what is not forced. The tutorial's warp
// (`T-warp`) queued its quest reply and then switched: the reply never
// reached the client, which so never ran the next trigger (`801-01`, "You
// got Identification (1)"). What is queued for the player goes out before
// the switch.

using RoseCommon::Packet::SrvQuestDataReply;

namespace {
struct SwitchSendsFirst : ::testing::Test {
  std::unique_ptr<EntitySystem> es = TestKit::entity_system();
  Entity ann = TestKit::character(*es, 10);
  Outbox& outbox() { return es->registry().ctx<Outbox>(); }
  void queue_reply() {
    outbox().send(Outbox::To::Entity, ann, SrvQuestDataReply::create(SrvQuestDataReply::TRIGGER_SUCCESS, 0, 1));
  }
};
}  // namespace

TEST_F(SwitchSendsFirst, ATeleportToAnotherMapSendsWhatIsQueuedBeforeTheSwitch) {
  queue_reply();
  es->teleport_entity(ann, 575360, 520248, 22);
  EXPECT_TRUE(outbox().messages.empty());
}

TEST_F(SwitchSendsFirst, WhatIsQueuedForOthersWaitsForTheTask) {
  const Entity bob = TestKit::character(*es, 11, 600000, 600000);  // out of view: no remove for him
  outbox().send(Outbox::To::Entity, bob, SrvQuestDataReply::create(SrvQuestDataReply::TRIGGER_SUCCESS, 0, 1));
  outbox().send(Outbox::To::OtherMap, ann, SrvQuestDataReply::create(SrvQuestDataReply::TRIGGER_SUCCESS, 0, 1));
  es->teleport_entity(ann, 575360, 520248, 22);
  EXPECT_EQ(2u, outbox().messages.size());
}

TEST_F(SwitchSendsFirst, OnTheSameMapItWaitsForTheTask) {
  queue_reply();
  es->teleport_entity(ann, 521000, 520000, 1);
  EXPECT_EQ(1u, outbox().messages.size());
}
