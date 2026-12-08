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

#include "croseisc.h"
#include "cnetwork_asio.h"
#include "epackettype.h"
#include "network_thread_pool.h"

namespace RoseCommon {

CRoseISC::CRoseISC() : CRoseClient() {
}

CRoseISC::CRoseISC(std::unique_ptr<Core::INetwork> _sock) : CRoseClient(std::move(_sock)) {
  socket_->registerOnReceived(std::bind(&CRoseISC::onReceived, this, std::placeholders::_1, std::placeholders::_2, std::placeholders::_3));
  socket_->registerOnSend(std::bind(&CRoseISC::onSend, this, std::placeholders::_1, std::placeholders::_2));
  socket_->registerOnConnected(std::bind(&CRoseISC::onConnected, this));
  socket_->registerOnShutdown(std::bind(&CRoseISC::onShutdown, this));

  socket_->reset_internal_buffer();
}

CRoseISC::~CRoseISC() {}

void CRoseISC::onConnected() {
  // Fired once the transport is up - after the TLS handshake in a TLS build.
  connected_.store(true, std::memory_order_release);
  reconnect_pacing_.connected(ReconnectPacing::Clock::now());

  // Arm the read here rather than at the call site, so that a link revived by
  // reconnect() starts receiving again. Nothing else re-posts a read on that
  // path: the error handler calls shutdown(), onShutdown() reconnects and
  // returns false, and shutdown() then bails out without re-arming - which
  // left the socket able to send but never receive.
  //
  // This is also the earliest safe point. Posting a read straight after
  // connect() would race the TLS handshake still in flight and abort it.
  start_recv();
}

void CRoseISC::onDisconnected() {
  // Covers both a clean teardown and a failed handshake: connect_impl() calls
  // OnDisconnected() on the error path too.
  connected_.store(false, std::memory_order_release);
}

bool CRoseISC::onShutdown() {
  connected_.store(false, std::memory_order_release);
  return true;
}

bool CRoseISC::is_outbound() const {
  const auto* socket = dynamic_cast<const Core::CNetwork_Asio*>(socket_.get());
  return socket && socket->isRemoteConnection();
}

void CRoseISC::reconnect_later(const char* peer) {
  const auto wait = reconnect_pacing_.next(ReconnectPacing::Clock::now());
  logger_->info("Link to the {} down; reconnecting in {} s", peer, wait.count());
  if (!reconnect_timer_) {
    reconnect_timer_ = std::make_unique<asio::steady_timer>(*Core::NetworkThreadPool::GetInstance().Get_IO_Service());
  }
  reconnect_timer_->expires_after(wait);
  reconnect_timer_->async_wait([this, peer](const asio::error_code& error) {
    if (error) return;  // cancelled: this link is going away
    if (socket_->reconnect()) {
      logger_->info("Reconnected to the {}.", peer);
    } else {
      reconnect_later(peer);
    }
  });
}

bool CRoseISC::onReceived([[maybe_unused]] uint16_t socket_id_, uint16_t& packet_size_, uint8_t* buffer_) {
  bool rtnVal = true;
  if (packet_size_ == 6) {
    packet_size_ = (uint16_t)buffer_[0];
    if (packet_size_ < 6 || packet_size_ > MAX_PACKET_SIZE) {
      logger_->debug("Client sent incorrect block header");
      socket_->reset_internal_buffer();
      return false;
    }

    logger_->trace("Received a packet header on CRoseISC: Header[{0}, 0x{1:04x}]", packet_size_, (uint16_t)CRosePacket::type(buffer_));

    if (packet_size_ > 6) return true;
  }

  logger_->debug("Received a packet on CRoseISC: Header[{0}, 0x{1:x}]",
                 CRosePacket::size(buffer_),
                 (uint16_t)CRosePacket::type(buffer_));

  auto res = std::make_unique<uint8_t[]>(CRosePacket::size(buffer_));
  std::memcpy(res.get(), buffer_, CRosePacket::size(buffer_));

  recv_mutex_.lock();
  recv_queue_.push(std::move(res));
  recv_mutex_.unlock();

  socket_->dispatch([this]() {
    if (true == socket_->is_active()) {
      recv_mutex_.lock();
      bool recv_empty = recv_queue_.empty();

      if (recv_empty == false)
      {
        bool rtnVal = true;
        std::unique_ptr<uint8_t[]> _buffer = std::move(recv_queue_.front());
        recv_queue_.pop();

        rtnVal = handlePacket(_buffer.get());
        _buffer.reset(nullptr);

        if (rtnVal == false) {
          // Abort connection
          logger_->debug("handlePacket returned false, disconnecting client.");
          socket_->shutdown();
        }
      }
      recv_mutex_.unlock();
    }
  });

  socket_->reset_internal_buffer();
  return rtnVal;
}

bool CRoseISC::onSend([[maybe_unused]] uint16_t socket_id_, [[maybe_unused]] uint8_t* _buffer) {
  // TODO: Encrypt the isc buffer.
  set_update_time(Core::Time::GetTickCount());
  return true;
}

bool CRoseISC::handlePacket(uint8_t* _buffer) {
  switch (CRosePacket::type(_buffer)) {
    case ePacketType::ISC_ALIVE:
      return true;
    default: {
      logger_->warn("Unknown Packet Type: 0x{0:x}",
                    static_cast<uint16_t>(CRosePacket::type( _buffer )));
      return false;
    }
  }
  return true;
}
}
