#include "gtest/gtest.h"

#include "kit/fake_network.h"

#include "cli_join_server_token_req.h"
#include "nodeclient.h"
#include "nodesessions.h"
#include "srv_accept_reply.h"
#include "srv_join_server_reply.h"

// The node's links that the servers' 5-minute idle timeout closes. In the
// world the game client sends nothing on its world (char) link (its
// PAKCS_ALIVE goes to the map), so once a join went through the link stays
// open while it is quiet: closing it made the char server drop the player's
// sessions. The node's own login and send timeouts still apply.

using namespace RoseCommon;
using namespace RoseCommon::Packet;

namespace {
class NodeIdleTimeout : public ::testing::Test {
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

  // The client joins the char server of session 7; the server answers `result`.
  void join(SrvJoinServerReply::JoinResult result) {
    {
      auto conn = connectionPoolMem.getConnection<NodeDB>();
      NodeSessionsTable table{};
      conn(sqlpp::delete_from(table).where(table.id == 7));
      conn(sqlpp::insert_into(table).set(table.id = 7, table.state = 1, table.charip = "10.0.0.2",
                                         table.charport = 29100, table.worldip = "", table.worldport = 0));
    }
    client->deliver(CliJoinServerTokenReq::create(7, "token"));
    ASSERT_EQ(1u, backends.size());
    auto& server = *backends.front();
    server.OnConnected();
    server.deliver(SrvAcceptReply::create(SrvAcceptReply::ACCEPTED, 1), true);
    server.deliver(SrvJoinServerReply::create(result, 0), true);
  }

  NodeGate gate;
  FakeNetwork* client = nullptr;
  std::vector<FakeNetwork*> backends;
  std::unique_ptr<NodeClient> node;
};
}  // namespace

TEST_F(NodeIdleTimeout, ALinkThatHasNotJoinedTimesOut) {
  EXPECT_TRUE(node->idle_timeout_applies());
}

TEST_F(NodeIdleTimeout, AJoinedWorldLinkDoesNot) {
  join(SrvJoinServerReply::OK);
  EXPECT_FALSE(node->idle_timeout_applies());
}

TEST_F(NodeIdleTimeout, ARefusedJoinStillTimesOut) {
  join(SrvJoinServerReply::INVALID_PASSWORD);
  EXPECT_TRUE(node->idle_timeout_applies());
}
