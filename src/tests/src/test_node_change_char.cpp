#include "gtest/gtest.h"

#include "kit/fake_network.h"

#include "cli_join_server_token_req.h"
#include "epackettype.h"
#include "nodeclient.h"
#include "nodesessions.h"
#include "srv_accept_reply.h"
#include "srv_chan_char_reply.h"
#include "srv_join_server_reply.h"

// Return to Select: the map's PAKCC_CHAN_CHAR_REPLY goes to the client on
// its zone link. The public client closes that link itself when it handles
// the reply; closed by the node first, the client saw the close before the
// reply and showed "Server Disconnected" on the select screen.

using namespace RoseCommon;
using namespace RoseCommon::Packet;

namespace {
class NodeChangeChar : public ::testing::Test {
 protected:
  static void SetUpTestSuite() { NodeSessions::open_in_memory(); }

  void SetUp() override {
    gate.now = [this]() { return now; };
    auto socket = std::make_unique<FakeNetwork>();
    client = socket.get();
    node = std::make_unique<NodeClient>(std::move(socket), gate, [this]() {
      auto backend = std::make_unique<FakeNetwork>();
      backends.push_back(backend.get());
      return std::unique_ptr<Core::INetwork>(std::move(backend));
    });
  }

  // The client is in the world on the map of session 9.
  FakeNetwork& on_map() {
    {
      auto conn = connectionPoolMem.getConnection<NodeDB>();
      NodeSessionsTable table{};
      conn(sqlpp::delete_from(table).where(table.id == 9));
      conn(sqlpp::insert_into(table).set(table.id = 9, table.state = 2, table.charip = "10.0.0.2",
                                         table.charport = 29100, table.worldip = "10.0.0.3", table.worldport = 29200));
    }
    client->deliver(CliJoinServerTokenReq::create(9, "token"));
    auto& map = *backends.back();
    map.OnConnected();
    map.deliver(SrvAcceptReply::create(SrvAcceptReply::ACCEPTED, 1), true);
    map.deliver(SrvJoinServerReply::create(SrvJoinServerReply::OK, 0), true);
    return map;
  }

  Node::Clock::time_point now = Node::Clock::now();
  NodeGate gate;
  FakeNetwork* client = nullptr;
  std::vector<FakeNetwork*> backends;
  std::unique_ptr<NodeClient> node;
};
}  // namespace

TEST_F(NodeChangeChar, TheReplyReachesTheClientAndItsLinkStaysOpen) {
  auto& map = on_map();
  map.deliver(SrvChanCharReply::create(), true);
  EXPECT_EQ(static_cast<uint16_t>(ePacketType::PAKCC_CHAN_CHAR_REPLY), client->sent_types().back());
  EXPECT_TRUE(map.shut_down);
  EXPECT_FALSE(client->shut_down);
}

TEST_F(NodeChangeChar, AClientThatKeepsTheLinkOpenIsClosedLater) {
  auto& map = on_map();
  map.deliver(SrvChanCharReply::create(), true);
  now += std::chrono::seconds(1);
  node->tick();
  EXPECT_FALSE(client->shut_down);
  now += std::chrono::seconds(10);
  node->tick();
  EXPECT_TRUE(client->shut_down);
}
