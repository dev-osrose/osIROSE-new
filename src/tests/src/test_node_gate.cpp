#include "gtest/gtest.h"

#include "kit/node_kit.h"

#include "cli_channel_list_req.h"
#include "cli_char_list_req.h"
#include "cli_join_server_token_req.h"
#include "config.h"
#include "epackettype.h"
#include "srv_join_server_reply.h"
#include "srv_login_reply.h"

// The node's limits on a connection: the packet rate and the
// flood kick, the time to log in, paced character selection, the send
// time-out and the player cap. Every value comes from nodeServer in the
// config; these are its defaults.

using namespace RoseCommon;
using namespace RoseCommon::Packet;
using namespace std::chrono_literals;

namespace {
size_t count_of(const FakeNetwork& socket, ePacketType type) {
  const auto types = socket.sent_types();
  return std::count(types.begin(), types.end(), static_cast<uint16_t>(type));
}

class NodeGateTest : public ::testing::Test {
 protected:
  static void SetUpTestSuite() { NodeSessions::open_in_memory(); }
  void SetUp() override { saved = Core::Config::getInstance().nodeServer(); }
  void TearDown() override { Core::Config::getInstance().nodeServer() = saved; }

  Core::Config::NodeServer saved;
  NodeHarness h;
};
}  // namespace

TEST_F(NodeGateTest, FramesPastTheRateAreHeldBack) {
  auto& login = h.log_in();
  for (int i = 0; i < 260; ++i) h.client->deliver(CliChannelListReq::create(1));
  // 200 at once, the login among them.
  EXPECT_EQ(199u, count_of(login, ePacketType::PAKCS_CHANNEL_LIST_REQ));
  EXPECT_FALSE(h.client->shut_down);
  h.time += 1s;
  for (int i = 0; i < 260; ++i) h.client->deliver(CliChannelListReq::create(1));
  EXPECT_EQ(299u, count_of(login, ePacketType::PAKCS_CHANNEL_LIST_REQ));
}

TEST_F(NodeGateTest, TwentyHeldSecondsOfThirtyCloseTheConnection) {
  h.log_in();
  for (int second = 0; second < 20; ++second) {
    for (int i = 0; i < 300; ++i) h.client->deliver(CliChannelListReq::create(1));
    h.time += 1s;
    h.node->tick();
    ASSERT_EQ(second == 19, h.client->shut_down) << second;
  }
}

TEST_F(NodeGateTest, NineteenHeldSecondsDoNot) {
  auto& login = h.log_in();
  login.deliver(SrvLoginReply::create(SrvLoginReply::OK, 0, 0), true);
  for (int second = 0; second < 40; ++second) {
    for (int i = 0; second < 19 && i < 300; ++i) h.client->deliver(CliChannelListReq::create(1));
    h.time += 1s;
    h.node->tick();
  }
  EXPECT_FALSE(h.client->shut_down);
}

TEST_F(NodeGateTest, AClientHasThirtySecondsToLogIn) {
  h.time += 29s;
  h.node->tick();
  EXPECT_FALSE(h.client->shut_down);
  h.time += 2s;
  h.node->tick();
  EXPECT_TRUE(h.client->shut_down);
}

TEST_F(NodeGateTest, ALoginInTimeKeepsTheConnection) {
  auto& login = h.log_in();
  login.deliver(SrvLoginReply::create(SrvLoginReply::OK, 0, 0), true);
  h.time += 60s;
  h.node->tick();
  EXPECT_FALSE(h.client->shut_down);
}

TEST_F(NodeGateTest, AJoinInTimeKeepsTheConnection) {
  NodeHarness::add_session(41, 1, "10.0.0.2", 29100);
  h.client->deliver(CliJoinServerTokenReq::create(41, "token"));
  auto& character = *h.backends.back();
  character.OnConnected();
  character.deliver(SrvAcceptReply::create(SrvAcceptReply::ACCEPTED, 1), true);
  character.deliver(SrvJoinServerReply::create(SrvJoinServerReply::OK, 41), true);
  h.time += 60s;
  h.node->tick();
  EXPECT_FALSE(h.client->shut_down);
}

TEST_F(NodeGateTest, CharacterListsPastTheirPaceWaitTheirTurn) {
  NodeHarness::add_session(42, 1, "10.0.0.2", 29100);
  h.client->deliver(CliJoinServerTokenReq::create(42, "token"));
  auto& character = *h.backends.back();
  character.OnConnected();
  character.deliver(SrvAcceptReply::create(SrvAcceptReply::ACCEPTED, 1), true);
  for (int i = 0; i < 7; ++i) h.client->deliver(CliCharListReq::create());
  EXPECT_EQ(5u, count_of(character, ePacketType::PAKCS_CHAR_LIST_REQ));
  h.time += 1s;
  h.node->tick();
  EXPECT_EQ(6u, count_of(character, ePacketType::PAKCS_CHAR_LIST_REQ));
  h.time += 1s;
  h.node->tick();
  EXPECT_EQ(7u, count_of(character, ePacketType::PAKCS_CHAR_LIST_REQ));
}

TEST_F(NodeGateTest, AClientThatStopsReadingIsDropped) {
  auto& login = h.log_in();
  login.deliver(SrvLoginReply::create(SrvLoginReply::OK, 0, 0), true);
  std::vector<uint8_t> buffer;
  CliChannelListReq::create(1).write_to_vector(buffer);
  buffer.resize(MAX_PACKET_SIZE + 1);  // encoded in place
  auto* frame = buffer.data();
  h.client->OnSend(0, frame);  // a write starts
  h.client->OnSent();          // and ends
  h.time += 90s;
  h.node->tick();
  EXPECT_FALSE(h.client->shut_down);

  h.client->OnSend(0, frame);  // a write that never ends
  h.time += 59s;
  h.node->tick();
  EXPECT_FALSE(h.client->shut_down);
  h.time += 2s;
  h.node->tick();
  EXPECT_TRUE(h.client->shut_down);
}

TEST_F(NodeGateTest, PastThePlayerCapALoginIsToldTooManyUsers) {
  Core::Config::getInstance().nodeServer().maxPlayers = 1;
  Node::hold(h.gate.players, 99);  // someone in the game
  auto& login = h.log_in();
  login.deliver(SrvLoginReply::create(SrvLoginReply::OK, 0, 0), true);
  ASSERT_FALSE(h.client->sent.empty());
  const auto& reply = h.client->sent.back();
  ASSERT_EQ(static_cast<uint16_t>(ePacketType::PAKLC_LOGIN_REPLY), static_cast<uint16_t>(CRosePacket::type(reply.data())));
  EXPECT_EQ(SrvLoginReply::TOO_MANY_USERS, SrvLoginReply::create(reply.data()).get_result());
  EXPECT_TRUE(login.shut_down);  // its link to the login is closed
}

TEST_F(NodeGateTest, APlayersJoinTakesAPlace) {
  Core::Config::getInstance().nodeServer().maxPlayers = 1;
  NodeHarness::add_session(43, 1, "10.0.0.2", 29100);
  h.client->deliver(CliJoinServerTokenReq::create(43, "token"));
  auto& character = *h.backends.back();
  character.OnConnected();
  character.deliver(SrvAcceptReply::create(SrvAcceptReply::ACCEPTED, 1), true);
  character.deliver(SrvJoinServerReply::create(SrvJoinServerReply::OK, 43), true);
  EXPECT_FALSE(Node::room(h.gate.players, 1, h.time, 30s));
  h.node.reset();  // the connection closes: the place stays for the grace
  EXPECT_FALSE(Node::room(h.gate.players, 1, h.time + 29s, 30s));
  EXPECT_TRUE(Node::room(h.gate.players, 1, h.time + 31s, 30s));
}

TEST_F(NodeGateTest, EveryLimitIsOffAtZero) {
  auto& config = Core::Config::getInstance().nodeServer();
  config.packetsPerSecond = 0;
  config.loginTimeoutSeconds = 0;
  config.charSelectPerSecond = 0;
  auto& login = h.log_in();
  for (int i = 0; i < 500; ++i) h.client->deliver(CliChannelListReq::create(1));
  EXPECT_EQ(500u, count_of(login, ePacketType::PAKCS_CHANNEL_LIST_REQ));
  h.time += 1h;
  h.node->tick();
  EXPECT_FALSE(h.client->shut_down);
}
