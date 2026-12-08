// Copyright 2016 Chirstopher Torres (Raven), L3nn0x
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
// http ://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

#ifndef _NODECLIENT_H_
#define _NODECLIENT_H_

#include <atomic>

#include "croseclient.h"
#include "node_gate.h"
#include "limits/flood_watch.h"
#include "srv_accept_reply.h"
#include "srv_srv_select_reply.h"
#include "srv_switch_server.h"
#include "srv_logout_reply.h"
#include "srv_chan_char_reply.h"

#include "cli_accept_req.h"
#include "cli_login_req.h"
#include "cli_join_server_req.h"

#include <array>
#include <deque>
#include <functional>
#include <mutex>
#include <optional>

class NodeClient : public RoseCommon::CRoseClient {
 public:
  // Opens the links to the servers; a real socket unless a test says.
  using BackendFactory = std::function<std::unique_ptr<Core::INetwork>()>;
  static std::unique_ptr<Core::INetwork> network_backend();

  NodeClient(std::unique_ptr<Core::INetwork> _sock, NodeGate& gate, BackendFactory make_backend = network_backend);

  // The limits that need time to pass: run every 250 ms.
  void tick() override;
  // Once a login or join went through, the link stays open while it is
  // quiet: in the world the game client sends nothing on its world (char)
  // link. The node's login and send timeouts still apply.
  [[nodiscard]] bool idle_timeout_applies() const override { return !logged_in_; }
  // Counted in the gate's connections from `address` until it closes.
  void admitted(std::string address);
  ~NodeClient();

 protected:
  virtual bool onShutdown();
  virtual bool handlePacket(uint8_t* _buffer) override;
  virtual bool handleServerPacket(uint8_t* _buffer) override;

  // Packet Helper Functions
  bool serverAcceptReply(RoseCommon::Packet::SrvAcceptReply&& P);
  bool serverSelectReply(RoseCommon::Packet::SrvSrvSelectReply&& P);
  bool serverSwitchServer(RoseCommon::Packet::SrvSwitchServer&& P);
  bool serverChangeCharReply(RoseCommon::Packet::SrvChanCharReply&& P);
  bool serverLogoutReply(RoseCommon::Packet::SrvLogoutReply&& P);
  bool serverLoginReply(const uint8_t* frame);
  bool serverJoinReply(const uint8_t* frame);
  
  bool clientAcceptReq(RoseCommon::Packet::CliAcceptReq&& P);

  // The link to the server the client logs in or joins through, sent
  // `first` once that server accepts.
  bool connect_backend(const std::string& ip, uint16_t port, const char* what, std::unique_ptr<uint8_t[]> first);
  void close_backend();
  // Joins the server of the login's session `session_id`.
  bool join(uint32_t session_id, std::unique_ptr<uint8_t[]> frame);
  // Whether the frame is within the packet rate (else it is dropped).
  bool within_rate(Node::Clock::time_point now);
  // Whether a character list, creation or deletion waits its turn instead.
  bool paced(const uint8_t* frame, Node::Clock::time_point now);
  // The player's place, held while this connection is open.
  void take_place(uint32_t session);

  NodeGate& gate_;
  BackendFactory make_backend_;
  uint32_t session_id_;
  std::unique_ptr<uint8_t[]> buffered_packet_;

  RoseCommon::PacketCodec map_crypt_;

  // The limits on this connection, used from the reading strand, the
  // writes' and the tick.
  std::mutex limits_mutex_;
  Node::Clock::time_point opened_;
  Node::Bucket packets_;
  Node::FloodWatch flood_;
  std::array<Node::Bucket, 3> char_select_;  // list, create, delete
  std::deque<std::pair<Node::Clock::time_point, std::unique_ptr<uint8_t[]>>> paced_;
  std::optional<Node::Clock::time_point> writing_since_;  // a write to the client not done
  // When the node closes a link the client kept after changing character.
  std::optional<Node::Clock::time_point> close_at_;
  std::atomic<bool> logged_in_ = false;
  std::optional<uint32_t> place_;
  std::optional<std::string> admitted_from_;
  std::unique_ptr<Core::INetwork> map_socket_;
};

#endif
