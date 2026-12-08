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

#include "connection.h"
#include "cnetwork_asio.h"
#include "nodeclient.h"
#include "packetfactory.h"
#include "croseserver.h"
#include "epackettype.h"
#include "config.h"
#include "nodesessions.h"
#include "rose_ssl_config.h"
#include "cli_join_server_token_req.h"
#include "srv_join_server_reply.h"
#include "srv_login_reply.h"

#include <cstring>

using namespace RoseCommon;

namespace {
const Core::Config::NodeServer& limits() { return Core::Config::getInstance().nodeServer(); }

Node::Rate packet_rate() { return {double(limits().packetBurst), double(limits().packetsPerSecond)}; }
Node::Rate char_select_rate() { return {double(limits().charSelectBurst), double(limits().charSelectPerSecond)}; }

// How long a client may keep its link after the change-character reply.
constexpr auto change_char_grace = std::chrono::seconds(10);

int64_t second_of(Node::Clock::time_point time) {
  return std::chrono::duration_cast<std::chrono::seconds>(time.time_since_epoch()).count();
}

std::unique_ptr<uint8_t[]> copy_frame(const uint8_t* frame) {
  const auto size = CRosePacket::size(frame);
  auto copy = std::make_unique<uint8_t[]>(size);
  std::memcpy(copy.get(), frame, size);
  return copy;
}

std::optional<size_t> char_select_kind(ePacketType type) {
  switch (type) {
    case ePacketType::PAKCS_CHAR_LIST_REQ: return 0;
    case ePacketType::PAKCS_CREATE_CHAR_REQ: return 1;
    case ePacketType::PAKCS_DELETE_CHAR_REQ: return 2;
    default: return std::nullopt;
  }
}
}  // namespace

std::unique_ptr<Core::INetwork> NodeClient::network_backend() { return std::make_unique<Core::CNetwork_Asio>(); }

NodeClient::NodeClient(std::unique_ptr<Core::INetwork> _sock, NodeGate& gate, BackendFactory make_backend)
  : CRoseClient( move( _sock ) ),
    gate_(gate),
    make_backend_(std::move(make_backend)),
    session_id_( 0 ),
    buffered_packet_(nullptr),
    map_socket_(nullptr),
    opened_(gate.now()),
    packets_(Node::full(packet_rate(), opened_)) {
  char_select_.fill(Node::full(char_select_rate(), opened_));
  socket_->registerOnShutdown(std::bind(&NodeClient::onShutdown, this));
  // A write in flight since when, for the send time-out.
  socket_->registerOnSend([this](uint16_t id, uint8_t* buffer) {
    {
      std::lock_guard<std::mutex> lock(limits_mutex_);
      if (!writing_since_) writing_since_ = gate_.now();
    }
    return onSend(id, buffer);
  });
  socket_->registerOnSent([this]() {
    std::lock_guard<std::mutex> lock(limits_mutex_);
    writing_since_.reset();
  });
}

NodeClient::~NodeClient() {
  close_backend();
  if (place_) Node::leave(gate_.players, *place_, gate_.now());
  if (admitted_from_) Node::release(gate_.admission, *admitted_from_);
}

void NodeClient::admitted(std::string address) { admitted_from_ = std::move(address); }

void NodeClient::take_place(uint32_t session) {
  std::lock_guard<std::mutex> lock(limits_mutex_);
  if (place_ == session) return;
  if (place_) Node::leave(gate_.players, *place_, gate_.now());
  Node::hold(gate_.players, session);
  place_ = session;
}

bool NodeClient::within_rate(Node::Clock::time_point now) {
  if (!limits().packetsPerSecond) return true;
  std::lock_guard<std::mutex> lock(limits_mutex_);
  if (Node::take(packets_, packet_rate(), now)) return true;
  Node::held(flood_, second_of(now));
  return false;
}

bool NodeClient::paced(const uint8_t* frame, Node::Clock::time_point now) {
  const auto kind = char_select_kind(CRosePacket::type(frame));
  if (!kind || !limits().charSelectPerSecond) return false;
  std::lock_guard<std::mutex> lock(limits_mutex_);
  const auto wait = Node::reserve(char_select_[*kind], char_select_rate(), now);
  if (wait <= Node::Clock::duration::zero()) return false;
  // A client asks when its screen changes; past a few in line it is
  // hammering, and the rest are dropped.
  if (paced_.size() < 2 * limits().charSelectBurst) paced_.emplace_back(now + wait, copy_frame(frame));
  return true;
}

void NodeClient::tick() {
  using std::chrono::seconds;
  const auto now = gate_.now();
  const char* why = nullptr;
  std::vector<std::unique_ptr<uint8_t[]>> due;
  {
    std::lock_guard<std::mutex> lock(limits_mutex_);
    while (!paced_.empty() && paced_.front().first <= now) {
      due.push_back(std::move(paced_.front().second));
      paced_.pop_front();
    }
    if (close_at_ && now >= *close_at_) {
      why = "it kept its link open after changing character";
    } else if (!logged_in_ && limits().loginTimeoutSeconds && now - opened_ >= seconds(limits().loginTimeoutSeconds)) {
      why = "it did not log in in time";
    } else if (limits().sendTimeoutSeconds && writing_since_ &&
               now - *writing_since_ >= seconds(limits().sendTimeoutSeconds)) {
      why = "it stopped reading";
    } else if (limits().floodKickSeconds &&
               Node::due(flood_, second_of(now), limits().floodKickSeconds, limits().floodWindowSeconds)) {
      why = "it flooded the node";
    }
  }
  if (why) {
    logger_->warn("Closed the client from {}: {}", get_address(), why);
    shutdown();
    return;
  }
  for (auto& frame : due) {
    if (map_socket_) map_socket_->send_data(std::move(frame));
  }
}

//---------------------------------
// SERVER PACKETS
bool NodeClient::serverAcceptReply([[maybe_unused]] Packet::SrvAcceptReply&& P) {
  logger_->trace( "NodeClient::serverAcceptReply start" );

#ifdef DYNAMIC_CRYPT
  map_crypt_.changeSeed(P.get_randValue());
#endif

  // Send the login packet to the server
  if (buffered_packet_) map_socket_->send_data(std::move(buffered_packet_));
  return true;
}

bool NodeClient::serverSelectReply(Packet::SrvSrvSelectReply&& P) {
  logger_->trace( "NodeClient::serverSelectReply start" );
  auto& config = Core::Config::getInstance();
  
  auto conn = connectionPoolMem.getConnection<NodeDB>();
  NodeSessionsTable table{};
  
  // A second server choice in the same session replaces the first.
  conn(sqlpp::delete_from(table).where(table.id == P.get_sessionId()));
  conn(insert_into(table).set(table.id = P.get_sessionId(), table.name = get_name(), table.state = 1, table.charip = P.get_ip(), table.charport = P.get_port()));
  session_id_ = P.get_sessionId();
  take_place(session_id_);
  
  auto packet = Packet::SrvSrvSelectReply::create(
    P.get_result(), P.get_sessionId(), P.get_cryptVal(),
    config.serverData().externalIp, config.charServer().clientPort); // Replace this with MY current ip address
    
  // Tell the client to connect to me!
  send(packet);
  return true;
}

bool NodeClient::serverSwitchServer(Packet::SrvSwitchServer&& P) {
  logger_->trace( "NodeClient::serverSwitchServer start" );
  auto& config = Core::Config::getInstance();
  
  auto conn = connectionPoolMem.getConnection<NodeDB>();
  NodeSessionsTable table{};
  conn(update(table).set(table.state = 2, table.worldip = P.get_ip(), table.worldport = P.get_port()).where(table.id == P.get_sessionId()));
  session_id_ = P.get_sessionId();
  
  auto packet = Packet::SrvSwitchServer::create(
    config.mapServer().clientPort, P.get_sessionId(), P.get_sessionSeed(), config.serverData().externalIp );

  // Tell the client to connect to me!
  send(packet);
  return true;
}

bool NodeClient::serverChangeCharReply(Packet::SrvChanCharReply&& P) {
  logger_->trace( "NodeClient::serverChangeCharReply start" );
  
  auto conn = connectionPoolMem.getConnection<NodeDB>();
  NodeSessionsTable table{};
  conn(update(table).set(table.state = 1).where(table.id == session_id_));
  
  // Let the client know they are allowed to change. It closes this link
  // itself when it handles the reply; closed here first, the client sees the
  // close before the reply and shows "Server Disconnected".
  send(P);
  close_backend();
  std::lock_guard<std::mutex> lock(limits_mutex_);
  close_at_ = gate_.now() + change_char_grace;
  return true;
}

bool NodeClient::serverLoginReply(const uint8_t* frame) {
  if (Packet::SrvLoginReply::create(frame).get_result() == Packet::SrvLoginReply::OK) {
    const auto grace = std::chrono::seconds(limits().playerGraceSeconds);
    if (!Node::room(gate_.players, limits().maxPlayers, gate_.now(), grace)) {
      logger_->info("Refused a login from {}: the node has its {} players", get_address(), limits().maxPlayers);
      close_backend();
      send(Packet::SrvLoginReply::create(Packet::SrvLoginReply::TOO_MANY_USERS, 0, 0));
      return true;
    }
    std::lock_guard<std::mutex> lock(limits_mutex_);
    logged_in_ = true;
  }
  send(copy_frame(frame));
  return true;
}

bool NodeClient::serverJoinReply(const uint8_t* frame) {
  if (Packet::SrvJoinServerReply::create(frame).get_result() == Packet::SrvJoinServerReply::OK) {
    take_place(session_id_);
    std::lock_guard<std::mutex> lock(limits_mutex_);
    logged_in_ = true;
  }
  send(copy_frame(frame));
  return true;
}

bool NodeClient::serverLogoutReply(Packet::SrvLogoutReply&& P) {
  logger_->trace( "NodeClient::serverLogoutReply start" );
  
  // Let the client know the reply from the server before dcing them.
  send(P);
  
  if(P.get_waitTime() <= 0)
  {
    map_socket_->shutdown(true);
    map_socket_->set_active(false);
    shutdown(true);
  }
  return true;
}

//---------------------------------
// CLIENT PACKETS
bool NodeClient::clientAcceptReq([[maybe_unused]] Packet::CliAcceptReq&& P) {
  logger_->trace( "NodeClient::clientAcceptReq start" );
  
  auto cryptKey = std::time(nullptr);
  auto packet = Packet::SrvAcceptReply::create(Packet::SrvAcceptReply::ACCEPTED, cryptKey);
  send(packet);
  
#ifdef DYNAMIC_CRYPT
  // This may need to move to OnRecv to init the table AFTER the packet above is sent
  crypt_.changeSeed(cryptKey);
#endif

  return true;
}

bool NodeClient::connect_backend(const std::string& ip, uint16_t port, const char* what,
                                 std::unique_ptr<uint8_t[]> first) {
  close_backend();
  auto backend = make_backend_();
  auto* raw = backend.get();
  backend->set_socket_id(0);
  backend->registerOnReceived(
      [this, raw](uint16_t, uint16_t& size, uint8_t* buffer) { return receive_server_frame(*raw, size, buffer); });
  backend->registerOnSend(std::bind(&NodeClient::onServerSend, this, std::placeholders::_1, std::placeholders::_2));
  backend->registerOnDisconnected([this]() { shutdown(); });
  // Reading starts once the TLS handshake is done: a read posted during it
  // aborts it. The client's first packet waits for the server's accept.
  backend->registerOnConnected([raw]() {
    raw->recv_data();
    raw->send_data(Packet::CliAcceptReq::create().getPacked());
  });
  backend->init(ip, port);
  if (!RoseCommon::ApplySslClientConfig(*backend, Core::Config::getInstance(), ip, what)) return false;
  buffered_packet_ = std::move(first);
  map_socket_ = std::move(backend);
  return map_socket_->connect();
}

void NodeClient::close_backend() {
  if (!map_socket_) return;
  map_socket_->shutdown(true);
  map_socket_->set_active(false);
}

bool NodeClient::join(uint32_t session_id, std::unique_ptr<uint8_t[]> frame) {
  auto conn = connectionPoolMem.getConnection<NodeDB>();
  NodeSessionsTable table{};

  session_id_ = session_id;
  const auto res = conn(sqlpp::select(table.state, table.charip, table.charport, table.worldip, table.worldport)
                            .from(table)
                            .where(table.id == session_id));
  if (res.empty()) {
    logger_->warn("A client joined with no session from the login, from {}", get_address());
    return false;
  }
  const auto& row = res.front();
  switch (static_cast<int>(row.state)) {
    case 0:  // Login server
    case 1:  // Character server
      return connect_backend(std::string{row.charip.value_or("")}, static_cast<uint16_t>(row.charport.value_or(0)),
                             "node -> char", std::move(frame));
    case 2:  // Map server
      return connect_backend(std::string{row.worldip.value_or("")}, static_cast<uint16_t>(row.worldport.value_or(0)),
                             "node -> map", std::move(frame));
    default:
      logger_->debug("Session {} has an unknown state {}", session_id, row.state);
      return false;
  }
}


//---------------------------------
// MISC FUNCTIONS
bool NodeClient::handlePacket(uint8_t* _buffer) {
  logger_->trace( "NodeClient::HandlePacket start" );
  auto& config = Core::Config::getInstance();
  const auto now = gate_.now();
  if (!within_rate(now)) return true;
  switch ( CRosePacket::type( _buffer ) ) {
    case ePacketType::PAKCS_ACCEPT_REQ:
      return clientAcceptReq(
          Packet::CliAcceptReq::create(_buffer));
    case ePacketType::PAKCS_LOGIN_REQ:
      set_name(Packet::CliLoginReq::create(_buffer).get_username());
      [[fallthrough]];
    case ePacketType::PAKCS_LOGIN_TOKEN_REQ:
      return connect_backend(config.nodeServer().loginIp, config.nodeServer().loginPort, "node -> login",
                             copy_frame(_buffer));

    // Character/Map server
    case ePacketType::PAKCS_JOIN_SERVER_REQ:
      return join(Packet::CliJoinServerReq::create(_buffer).get_sessionId(), copy_frame(_buffer));
    case ePacketType::PAKCS_JOIN_SERVER_TOKEN_REQ:
      return join(Packet::CliJoinServerTokenReq::create(_buffer).get_sessionId(), copy_frame(_buffer));
    default:
      // Everything else goes to the server the client logged in or joined
      // through; before that there is none, and the client is closed.
      if (!map_socket_) {
        logger_->debug("A client from {} sent 0x{:04x} before logging in", get_address(),
                       static_cast<uint16_t>(CRosePacket::type(_buffer)));
        return false;
      }
      if (!paced(_buffer, now)) map_socket_->send_data(copy_frame(_buffer));
      return true;
  }
}

bool NodeClient::handleServerPacket(uint8_t* _buffer) {
  logger_->trace( "NodeClient::HandleServerPacket start" );
  switch ( CRosePacket::type( _buffer ) ) {
    case ePacketType::PAKSS_ACCEPT_REPLY:
      return serverAcceptReply(
          Packet::SrvAcceptReply::create(_buffer));
    case ePacketType::PAKLC_SRV_SELECT_REPLY:
      return serverSelectReply(
        Packet::SrvSrvSelectReply::create(_buffer));
    case ePacketType::PAKCC_SWITCH_SERVER:
      return serverSwitchServer(
        Packet::SrvSwitchServer::create(_buffer));
    case ePacketType::PAKCC_CHAN_CHAR_REPLY:
      return serverChangeCharReply(
        Packet::SrvChanCharReply::create(_buffer));
    case ePacketType::PAKWC_LOGOUT_REPLY:
      return serverLogoutReply(
        Packet::SrvLogoutReply::create(_buffer));
    case ePacketType::PAKLC_LOGIN_REPLY:
      return serverLoginReply(_buffer);
    case ePacketType::PAKSC_JOIN_SERVER_REPLY:
      return serverJoinReply(_buffer);
    default:
    {
      auto res = std::make_unique<uint8_t[]>( CRosePacket::size(_buffer) );
      std::memcpy(res.get(), _buffer, CRosePacket::size(_buffer));
      send( std::move(res) );
      return true;
    }
  }
  return true;
}

bool NodeClient::onShutdown() {
  logger_->trace("NodeClient::onShutdown()");
  set_active(false);
  close_backend();
  return true;
}