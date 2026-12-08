#include "gtest/gtest.h"

#include "kit/fake_network.h"

#include "cli_accept_req.h"
#include "cli_char_list_req.h"
#include "cli_join_server_token_req.h"
#include "cli_login_token_req.h"
#include "config.h"
#include "epackettype.h"
#include "nodeclient.h"
#include "nodesessions.h"
#include "srv_accept_reply.h"
#include "srv_login_reply.h"

#include <random>

// The node between the client and the servers: it opens the link the client
// asks for, passes frames both ways, and nothing a client sends crashes it.

using namespace RoseCommon;
using namespace RoseCommon::Packet;

namespace {
uint16_t type_of(ePacketType type) { return static_cast<uint16_t>(type); }

class NodeProxy : public ::testing::Test {
 protected:
  static void SetUpTestSuite() { NodeSessions::open_in_memory(); }

  void SetUp() override {
    auto socket = std::make_unique<FakeNetwork>();
    client = socket.get();
    node = std::make_unique<NodeClient>(std::move(socket), gate, [this]() {
      auto backend = std::make_unique<FakeNetwork>();
      backends.push_back(backend.get());
      return std::unique_ptr<Core::INetwork>(std::move(backend));
    });
  }

  void add_session(uint32_t id, int state, const std::string& ip, uint16_t port) {
    auto conn = connectionPoolMem.getConnection<NodeDB>();
    NodeSessionsTable table{};
    conn(sqlpp::delete_from(table).where(table.id == id));
    conn(sqlpp::insert_into(table).set(table.id = id, table.state = state, table.charip = ip, table.charport = port,
                                       table.worldip = ip, table.worldport = port));
  }

  NodeGate gate;
  FakeNetwork* client = nullptr;
  std::vector<FakeNetwork*> backends;
  std::unique_ptr<NodeClient> node;
};
}  // namespace

// The original forwarded it to a server link that did not exist yet.
TEST_F(NodeProxy, AFrameBeforeAnyServerLinkClosesTheConnection) {
  client->deliver(CliCharListReq::create());
  EXPECT_TRUE(client->shut_down);
  EXPECT_TRUE(backends.empty());
}

TEST_F(NodeProxy, ATokenLoginReachesTheLoginServer) {
  auto& config = Core::Config::getInstance();
  client->deliver(CliLoginTokenReq::create("token"));
  ASSERT_EQ(1u, backends.size());
  auto& login = *backends.front();
  EXPECT_EQ(config.nodeServer().loginIp, login.ip);
  EXPECT_EQ(config.nodeServer().loginPort, login.port);
  ASSERT_TRUE(login.connected);

  login.OnConnected();  // the handshake is done
  EXPECT_EQ(std::vector<uint16_t>{type_of(ePacketType::PAKCS_ACCEPT_REQ)}, login.sent_types());

  login.deliver(SrvAcceptReply::create(SrvAcceptReply::ACCEPTED, 1), true);
  EXPECT_EQ(type_of(ePacketType::PAKCS_LOGIN_TOKEN_REQ), login.sent_types().back());

  login.deliver(SrvLoginReply::create(SrvLoginReply::OK, 0, 0), true);
  ASSERT_FALSE(client->sent.empty());
  EXPECT_EQ(type_of(ePacketType::PAKLC_LOGIN_REPLY), client->sent_types().back());

  client->deliver(CliCharListReq::create());
  EXPECT_EQ(type_of(ePacketType::PAKCS_CHAR_LIST_REQ), login.sent_types().back());
  EXPECT_FALSE(client->shut_down);
}

// The read a server frame finished was the server link's to start over:
// the client's was reset instead, mid-read, and the server link's next
// frame was taken whole for a body ("illegal block").
TEST_F(NodeProxy, AServerFrameStartsTheServerLinksReadOver) {
  client->deliver(CliLoginTokenReq::create("token"));
  auto& login = *backends.front();
  login.OnConnected();
  const int client_resets = client->resets;
  login.deliver(SrvAcceptReply::create(SrvAcceptReply::ACCEPTED, 1), true);
  EXPECT_EQ(1, login.resets);
  EXPECT_EQ(client_resets, client->resets);
}

TEST_F(NodeProxy, ATokenJoinGoesToTheServerOfItsSession) {
  add_session(7, 1, "10.0.0.2", 29100);
  client->deliver(CliJoinServerTokenReq::create(7, "token"));
  ASSERT_EQ(1u, backends.size());
  EXPECT_EQ("10.0.0.2", backends.front()->ip);
  EXPECT_EQ(29100, backends.front()->port);
}

TEST_F(NodeProxy, AJoinWithoutASessionIsRefused) {
  client->deliver(CliJoinServerTokenReq::create(12345, "token"));
  EXPECT_TRUE(backends.empty());
  EXPECT_TRUE(client->shut_down);
}

// Both links queued their frames together, so a server's frame handled
// before an earlier client frame was taken for the client's (and the other
// way round).
TEST_F(NodeProxy, ServerFramesAndClientFramesStayApart) {
  client->deliver(CliLoginTokenReq::create("token"));
  auto& login = *backends.front();
  login.OnConnected();
  login.deliver(SrvAcceptReply::create(SrvAcceptReply::ACCEPTED, 1), true);
  login.sent.clear();

  client->hold = true;
  client->deliver(CliCharListReq::create());
  login.deliver(SrvLoginReply::create(SrvLoginReply::OK, 0, 0), true);
  ASSERT_EQ(2u, client->held.size());
  client->held[1]();  // the server's frame first
  client->held[0]();

  EXPECT_EQ(std::vector<uint16_t>{type_of(ePacketType::PAKLC_LOGIN_REPLY)}, client->sent_types());
  EXPECT_EQ(std::vector<uint16_t>{type_of(ePacketType::PAKCS_CHAR_LIST_REQ)}, login.sent_types());
}

// One connection for every frame, opened again after each refusal, so later
// frames also meet the links earlier ones made.
TEST_F(NodeProxy, NoClientFrameCrashesIt) {
  auto& limits = Core::Config::getInstance().nodeServer();
  const auto rate = limits.packetsPerSecond;
  limits.packetsPerSecond = 0;  // thousands of frames at once
  add_session(0, 1, "10.0.0.2", 29100);
  add_session(1, 2, "10.0.0.3", 29200);
  std::mt19937 random(259);
  for (uint16_t type = 0x500; type < 0x7FF; ++type) {  // past the last client packet too
    for (int round = 0; round < 20; ++round) {
      std::vector<uint8_t> frame(6 + random() % 64);
      for (auto& byte : frame) byte = static_cast<uint8_t>(random() % 4 == 0 ? random() : random() % 3);
      const auto size = static_cast<uint16_t>(frame.size());
      std::memcpy(frame.data(), &size, 2);
      std::memcpy(frame.data() + 2, &type, 2);
      frame[4] = frame[5] = 0;
      client->shut_down = false;
      client->deliver(frame);
      if (!backends.empty()) backends.back()->OnConnected();
    }
  }  // The frames got through: logins and joins opened links.
  EXPECT_GT(backends.size(), 20u);
  limits.packetsPerSecond = rate;
}

