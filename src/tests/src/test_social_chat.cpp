#include "gtest/gtest.h"

#include "chat/allied_chat.h"
#include "chat/shout_chat.h"
#include "chat/whisper_chat.h"
#include "cli_allied_chat.h"
#include "cli_allied_shout_chat.h"
#include "cli_shout_chat.h"
#include "cli_whisper_chat.h"
#include "components/basic_info.h"
#include "components/muted.h"
#include "components/position.h"
#include "kit/test_kit.h"
#include "outbox.h"
#include "packetfactory.h"
#include "srv_allied_chat.h"
#include "srv_allied_shout_chat.h"
#include "srv_announce_chat.h"
#include "srv_shout_chat.h"
#include "srv_whisper_chat.h"

// Chat beyond those in view: a shout reaches three of the map's sectors
// around the shouter's (CZoneTHREAD::SendShout), an allied shout only its
// team there, allied chat its team in view; a whisper to someone on this
// map is given here, the rest go through the character server.

using namespace RoseCommon::Packet;

namespace {
constexpr float x0 = 520000;

class SocialChatTest : public ::testing::Test {
 protected:
  void SetUp() override {
    es = TestKit::entity_system();
    me = TestKit::character(*es, 10, x0, x0);
    near = TestKit::character(*es, 11, x0 + 3 * 5000, x0);  // three sectors over
    far = TestKit::character(*es, 12, x0 + 4 * 5000, x0);
  }
  Registry& registry() { return es->registry(); }
  template <class Packet>
  std::vector<Entity> heard() {
    std::vector<Entity> who;
    for (const auto& m : registry().ctx<Outbox>().messages) {
      if (dynamic_cast<const Packet*>(m.packet.get())) {
        EXPECT_EQ(Outbox::To::Entity, m.to);
        who.push_back(m.entity);
      }
    }
    std::ranges::sort(who);
    return who;
  }
  std::vector<Entity> sorted(std::vector<Entity> v) {
    std::ranges::sort(v);
    return v;
  }

  std::unique_ptr<EntitySystem> es;
  Entity me = entt::null;
  Entity near = entt::null;
  Entity far = entt::null;
};
}  // namespace

TEST_F(SocialChatTest, AShoutReachesThreeSectorsAround) {
  Chat::shout_chat(*es, me, CliShoutChat::create("hello"));
  EXPECT_EQ(sorted({me, near}), heard<SrvShoutChat>());
}

TEST_F(SocialChatTest, AnAlliedShoutReachesOnlyItsTeam) {
  registry().get<Component::BasicInfo>(me).teamId = 5;
  registry().get<Component::BasicInfo>(far).teamId = 5;
  registry().get<Component::Position>(far).x = x0 + 1000;
  Chat::allied_shout(*es, me, CliAlliedShoutChat::create("allies"));
  EXPECT_EQ(sorted({me, far}), heard<SrvAlliedShoutChat>());
  ASSERT_FALSE(registry().ctx<Outbox>().messages.empty());
  const auto* said = dynamic_cast<const SrvAlliedShoutChat*>(registry().ctx<Outbox>().messages.front().packet.get());
  EXPECT_EQ(5u, said->get_team());
  EXPECT_EQ("Player10", said->get_sender());
}

TEST_F(SocialChatTest, AlliedChatReachesItsTeamInView) {
  registry().get<Component::BasicInfo>(me).teamId = 5;
  const auto mate = TestKit::character(*es, 13, x0 + 100, x0);
  registry().get<Component::BasicInfo>(mate).teamId = 5;
  TestKit::character(*es, 14, x0 + 100, x0);  // another team
  Chat::allied_chat(*es, me, CliAlliedChat::create("near allies"));
  EXPECT_EQ(sorted({me, mate}), heard<SrvAlliedChat>());
}

TEST_F(SocialChatTest, AMutedPlayerShoutsNothing) {
  registry().emplace<Component::Muted>(me, std::chrono::system_clock::now() + std::chrono::minutes(5));
  Chat::shout_chat(*es, me, CliShoutChat::create("hello"));
  Chat::allied_shout(*es, me, CliAlliedShoutChat::create("hello"));
  Chat::allied_chat(*es, me, CliAlliedChat::create("hello"));
  EXPECT_TRUE(registry().ctx<Outbox>().messages.empty());
}

TEST_F(SocialChatTest, AWhisperToSomeoneHereIsGivenHere) {
  Chat::whisper_chat(*es, me, CliWhisperChat::create("Player12", "psst"));
  EXPECT_EQ(std::vector<Entity>{far}, heard<SrvWhisperChat>());
  registry().ctx<Outbox>().messages.clear();
  Chat::whisper_chat(*es, me, CliWhisperChat::create("Elsewhere", "psst"));  // to the character server
  EXPECT_TRUE(registry().ctx<Outbox>().messages.empty());
}

TEST(SocialChatPackets, TheServersReadAlliedChatAndAnnouncements) {
  RoseCommon::register_recv_packets();
  RoseCommon::register_send_packets();
  std::vector<uint8_t> buffer;
  CliAlliedChat::create("a").write_to_vector(buffer);
  EXPECT_NE(nullptr, RoseCommon::fetchPacket(buffer.data()));
  buffer.clear();
  CliAlliedShoutChat::create("a").write_to_vector(buffer);
  EXPECT_NE(nullptr, RoseCommon::fetchPacket(buffer.data()));
  buffer.clear();
  SrvAnnounceChat::create("a", "GM").write_to_vector(buffer);
  EXPECT_NE(nullptr, RoseCommon::fetchPacket<true>(buffer.data()));
}
