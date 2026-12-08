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

#include "cnetwork_asio.h"
#include "nodeserver.h"
#include "nodeclient.h"
#include "epackettype.h"
#include "config.h"
#include "platform_defines.h"

NodeServer::NodeServer(NodeGate& gate) : CRoseServer(false), client_count_(0), server_count_(0), gate_(gate) {}

NodeServer::~NodeServer() { socket_->shutdown(true); }

void NodeServer::OnAccepted(std::unique_ptr<Core::INetwork> _sock) {
  std::string _address = _sock->get_address();
  const auto& limits = Core::Config::getInstance().nodeServer();
  if (!Node::admit(gate_.admission, _address, limits.maxConnections, limits.maxConnectionsPerAddress)) {
    logger_->warn("Refused a connection from {}: too many open", _address);
    _sock->shutdown(true);
    return;
  }

  std::lock_guard<std::mutex> lock(client_list_mutex_);
  std::shared_ptr<NodeClient> nClient = std::make_shared<NodeClient>(std::move(_sock), gate_);
  nClient->admitted(_address);
  nClient->set_id(server_count_++);
  nClient->set_update_time(Core::Time::GetTickCount());
  nClient->set_active(true);
  nClient->start_recv();
  
  logger_->info("Client connected from: {}", _address.c_str());
  client_list_.push_front(std::move(nClient));
}
