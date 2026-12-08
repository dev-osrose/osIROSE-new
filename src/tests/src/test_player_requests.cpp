#include "gtest/gtest.h"

#include "kit/test_kit.h"

#include "chat_line.h"
#include "chat/normal_chat.h"
#include "chat/shout_chat.h"
#include "cli_normal_chat.h"
#include "cli_revive_req.h"
#include "cli_shout_chat.h"
#include "cli_teleport_req.h"
#include "combat/combat.h"
#include "combat/revive.h"
#include "components/destination.h"
#include "components/warpgate.h"
#include "map/change_map.h"
#include "srv_normal_chat.h"
#include "srv_set_animation.h"
#include "srv_shout_chat.h"
#include "systems/emotes.h"

// Emotes, chat, revive and gates take only what the client could ask for.

namespace {
constexpr float here = 520000;

template <typename Packet>
std::vector<const Packet*> sent(EntitySystem& es) {
  std::vector<const Packet*> found;
  for (const auto& m : es.registry().ctx<Outbox>().messages) {
    if (const auto* p = dynamic_cast<const Packet*>(m.packet.get())) found.push_back(p);
  }
  return found;
}

// A gate of the map, 2 m wide, at (x, y), to (to_x, to_y) on `map`.
Entity gate(EntitySystem& es, int16_t id, float x, float y, float to_x, float to_y, uint16_t map = 1) {
  auto& registry = es.registry();
  const auto entity = registry.create();
  registry.emplace<Component::Warpgate>(entity, id, x - 100, y - 100, 0.f, x + 100, y + 100, 0.f, map);
  registry.emplace<Component::Destination>(entity, to_x, to_y, int16_t{0}, uint16_t{0});
  return entity;
}
}  // namespace

// Every client in view looks the motion up without a bounds check: one bad
// id would crash all of them.
TEST(PlayerRequests, OnlyTheClientsEmoteMotionsAreShown) {
  auto registry = TestKit::registry();
  const auto player = TestKit::player(registry);
  for (const uint16_t motion : {0, 1, 14, 17, 21, 33, 52, 54, 999, 0xFFFF}) Systems::emote(registry, player, motion, 0);
  Systems::emote(registry, player, 22, 1);       // a value no client sets
  Systems::emote(registry, player, 22, 0x8001);
  EXPECT_TRUE(registry.ctx<Outbox>().messages.empty());

  for (const uint16_t motion : {15, 16, 22, 32, 53}) Systems::emote(registry, player, motion, 0);
  EXPECT_EQ(5u, registry.ctx<Outbox>().messages.size());
}

TEST(PlayerRequests, AnEmoteWithTheStopBitStopsTheWalk) {
  auto registry = TestKit::registry();
  const auto player = TestKit::player(registry);
  registry.emplace<Component::Destination>(player);
  Systems::emote(registry, player, 22, 0x8000);
  EXPECT_FALSE(registry.all_of<Component::Destination>(player));
}

TEST(PlayerRequests, ChatLinesAreCapped) {
  EXPECT_EQ("hello", Chat::line("hello"));
  EXPECT_EQ(Chat::max_line, Chat::line(std::string(500, 'a')).size());
  // Not in the middle of a UTF-8 character: "é" is two bytes.
  std::string accents;
  for (int i = 0; i < 100; ++i) accents += "\xc3\xa9";
  const auto capped = Chat::line(accents);
  EXPECT_EQ(128u, capped.size());
}

TEST(PlayerRequests, ALongChatLineGoesOutCapped) {
  const auto es = TestKit::entity_system();
  const auto player = TestKit::character(*es, 1);
  Chat::normal_chat(*es, player, RoseCommon::Packet::CliNormalChat::create(std::string(400, 'x')));
  const auto said = sent<RoseCommon::Packet::SrvNormalChat>(*es);
  ASSERT_EQ(1u, said.size());
  EXPECT_EQ(Chat::max_line, said.front()->get_message().size());
}

TEST(PlayerRequests, AnOverlongShoutIsIgnored) {
  const auto es = TestKit::entity_system();
  const auto player = TestKit::character(*es, 1);
  Chat::shout_chat(*es, player, RoseCommon::Packet::CliShoutChat::create(std::string(130, 'x')));
  EXPECT_TRUE(sent<RoseCommon::Packet::SrvShoutChat>(*es).empty());
  Chat::shout_chat(*es, player, RoseCommon::Packet::CliShoutChat::create(std::string(129, 'x')));
  EXPECT_EQ(1u, sent<RoseCommon::Packet::SrvShoutChat>(*es).size());
}

// The dead pick from the death dialog's buttons; reviving where one fell has
// none (the original dropped such a client).
TEST(PlayerRequests, TheDeadReviveOnlyByTheirButtons) {
  const auto es = TestKit::entity_system();
  const auto player = TestKit::character(*es, 1, here + 3000, here);
  es->get_component<Component::Life>(player).hp = 0;

  Battle::revive(*es, player, RoseCommon::Packet::CliReviveReq::create(RoseCommon::Packet::CliReviveReq::CURRENT_POSITION));
  EXPECT_EQ(0, es->get_component<Component::Life>(player).hp);

  Battle::revive(*es, player, RoseCommon::Packet::CliReviveReq::create(RoseCommon::Packet::CliReviveReq::START_POSITION));
  EXPECT_EQ(30, es->get_component<Component::Life>(player).hp);
}

// The living are answered where they stand, with no healing: the original
// sent them to a respawn point for free.
TEST(PlayerRequests, ALivingReviveHealsNobodyAndMovesNobody) {
  const auto es = TestKit::entity_system();
  const auto player = TestKit::character(*es, 1, here + 3000, here);
  es->get_component<Component::Life>(player).hp = 10;

  Battle::revive(*es, player, RoseCommon::Packet::CliReviveReq::create(RoseCommon::Packet::CliReviveReq::START_POSITION));

  EXPECT_EQ(10, es->get_component<Component::Life>(player).hp);
  EXPECT_EQ(here + 3000, es->get_component<Component::Position>(player).x);
}

TEST(PlayerRequests, ATeleportGoesThroughTheGateTheClientNames) {
  const auto es = TestKit::entity_system();
  const auto player = TestKit::character(*es, 1, here, here);
  gate(*es, 7, here + 1000, here, 100000, 100000);      // near, named
  gate(*es, 8, here + 200, here, 300000, 300000);       // nearer, not named

  Map::teleport_request(*es, player, RoseCommon::Packet::CliTeleportReq::create(7, here, here));

  EXPECT_EQ(100000, es->get_component<Component::Position>(player).x);
}

TEST(PlayerRequests, AGateFarAwayOrUnknownTakesNobody) {
  const auto es = TestKit::entity_system();
  const auto player = TestKit::character(*es, 1, here, here);
  gate(*es, 7, here + 9000, here, 100000, 100000);  // 89 m from the gate's edge

  Map::teleport_request(*es, player, RoseCommon::Packet::CliTeleportReq::create(7, here, here));
  Map::teleport_request(*es, player, RoseCommon::Packet::CliTeleportReq::create(99, here, here));
  // Near the gate by its word only: where the server has it counts.
  Map::teleport_request(*es, player, RoseCommon::Packet::CliTeleportReq::create(7, here + 9000, here));

  EXPECT_EQ(here, es->get_component<Component::Position>(player).x);
}

// The Lua warp scripts give no gate ids (0) yet: the nearest gate in reach.
TEST(PlayerRequests, AGateWithoutAnIdIsTheNearestInReach) {
  const auto es = TestKit::entity_system();
  const auto player = TestKit::character(*es, 1, here, here);
  gate(*es, 0, here + 3000, here, 100000, 100000);
  gate(*es, 0, here + 1000, here, 200000, 200000);
  gate(*es, 0, here + 90000, here, 300000, 300000);

  Map::teleport_request(*es, player, RoseCommon::Packet::CliTeleportReq::create(5, here, here));

  EXPECT_EQ(200000, es->get_component<Component::Position>(player).x);
}
