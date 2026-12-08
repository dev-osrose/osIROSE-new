#pragma once

#include "kit/fake_network.h"

#include "cli_login_token_req.h"
#include "nodeclient.h"
#include "nodesessions.h"
#include "srv_accept_reply.h"

#include <memory>
#include <vector>

// A NodeClient on fake sockets, with a gate whose clock the test moves.
struct NodeHarness {
  NodeGate gate;
  Node::Clock::time_point time{};
  FakeNetwork* client = nullptr;
  std::vector<FakeNetwork*> backends;
  std::unique_ptr<NodeClient> node;

  NodeHarness() {
    gate.now = [this]() { return time; };
    open();
  }

  // A new connection (the last one closes).
  void open() {
    node.reset();
    backends.clear();
    auto socket = std::make_unique<FakeNetwork>();
    client = socket.get();
    node = std::make_unique<NodeClient>(std::move(socket), gate, [this]() {
      auto backend = std::make_unique<FakeNetwork>();
      backends.push_back(backend.get());
      return std::unique_ptr<Core::INetwork>(std::move(backend));
    });
  }

  // A token login, the login server's link up and accepting.
  FakeNetwork& log_in() {
    client->deliver(RoseCommon::Packet::CliLoginTokenReq::create("token"));
    auto& login = *backends.back();
    login.OnConnected();
    login.deliver(RoseCommon::Packet::SrvAcceptReply::create(RoseCommon::Packet::SrvAcceptReply::ACCEPTED, 1), true);
    return login;
  }

  static void add_session(uint32_t id, int state, const std::string& ip, uint16_t port) {
    auto conn = connectionPoolMem.getConnection<NodeDB>();
    NodeSessionsTable table{};
    conn(sqlpp::delete_from(table).where(table.id == id));
    conn(sqlpp::insert_into(table).set(table.id = id, table.state = state, table.charip = ip, table.charport = port,
                                       table.worldip = ip, table.worldport = port));
  }
};
