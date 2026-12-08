#include "gtest/gtest.h"

#include "kit/test_kit.h"

#include "cli_set_animation.h"
#include "combat/player.h"
#include "srv_set_animation.h"
#include "systems/emotes.h"

// The ECS seams of phase 0.7 and the first system on them: systems run on a
// registry, handlers on an EntitySystem made without MariaDB, Lua or clients,
// and what is sent waits in the outbox.

namespace {
// The outbox's one message, if it goes `to` `entity` and is a `Packet`.
template <typename Packet>
const Packet* only_message(const Outbox& outbox, Outbox::To to, Entity entity) {
  if (outbox.messages.size() != 1) return nullptr;
  const auto& message = outbox.messages.front();
  if (message.to != to || message.entity != entity) return nullptr;
  return dynamic_cast<const Packet*>(message.packet.get());
}
}  // namespace

TEST(EcsKit, AnEmoteGoesToThoseNearby) {
  auto registry = TestKit::registry();
  const auto player = TestKit::player(registry, 7);

  Systems::emote(registry, player, 22, 0x8000);

  const auto* sent = only_message<RoseCommon::Packet::SrvSetAnimation>(registry.ctx<Outbox>(), Outbox::To::Nearby, player);
  ASSERT_NE(nullptr, sent);
  EXPECT_EQ(7, sent->get_object_id());
  EXPECT_EQ(22, sent->get_id());
  EXPECT_EQ(0x8000, sent->get_value());
}

TEST(EcsKit, AnEntitySystemStartsWithoutADatabaseOrLua) {
  RoseCommon::ItemDef boots;
  boots.type = RoseCommon::ItemType::ITEM_BOOTS;
  boots.id = 2;
  boots.move_speed = 70;
  const auto es = TestKit::entity_system(TestKit::game_data({boots}));

  ASSERT_NE(nullptr, es->game_data().item(RoseCommon::ItemType::ITEM_BOOTS, 2));
  EXPECT_EQ(70, es->game_data().item(RoseCommon::ItemType::ITEM_BOOTS, 2)->move_speed);
  EXPECT_TRUE(es->registry().ctx<Outbox>().messages.empty());
}

// A packet in, the packets out.
TEST(EcsKit, TheEmoteHandlerQueuesTheReply) {
  const auto es = TestKit::entity_system();
  const auto player = TestKit::player(es->registry(), 3);

  Player::set_animation(*es, player, RoseCommon::Packet::CliSetAnimation::create(22, 0));

  const auto* sent =
      only_message<RoseCommon::Packet::SrvSetAnimation>(es->registry().ctx<Outbox>(), Outbox::To::Nearby, player);
  ASSERT_NE(nullptr, sent);
  EXPECT_EQ(3, sent->get_object_id());
  EXPECT_EQ(22, sent->get_id());
}

// run() sends what each task left in the outbox (here to nobody: no clients).
TEST(EcsKit, RunEmptiesTheOutboxAfterEachTask) {
  const auto es = TestKit::entity_system();
  const auto player = TestKit::player(es->registry(), 3);
  size_t queued = 0;
  es->add_task([player](EntitySystem& self) {
    self.registry().ctx<Outbox>().send(Outbox::To::Nearby, player, RoseCommon::Packet::SrvSetAnimation::create());
  });
  es->add_task([&queued](EntitySystem& self) {
    queued = self.registry().ctx<Outbox>().messages.size();
    self.stop();  // run() returns once the queue is stopped
  });

  es->run();

  EXPECT_EQ(0u, queued);
}
