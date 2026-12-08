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

#ifndef _CROSEISC_H_
#define _CROSEISC_H_

#include <asio/steady_timer.hpp>

#include <atomic>
#include <memory>

#include "croseclient.h"
#include "reconnect_pacing.h"

namespace RoseCommon {

class CRoseISC : public CRoseClient {
 public:
  CRoseISC();
  CRoseISC(std::unique_ptr<Core::INetwork> _sock);
  virtual ~CRoseISC();

  /*!
   * \brief Whether this link is currently connected to its peer.
   *
   * Driven purely by the socket's connect/disconnect callbacks, so it starts
   * false and only becomes true once the transport - including the TLS
   * handshake - has actually come up.
   *
   * \note Use this, not is_active(), to report the state of an outbound link.
   *       is_active() is a liveness flag that CRoseClient's constructor raises
   *       eagerly, so it reads true on a socket that has never connected and
   *       stays true after a failed handshake.
   */
  [[nodiscard]] bool is_connected() const {
    return connected_.load(std::memory_order_acquire);
  }

 protected:
  // Override the callback functions we will use only
  //
  // Derived classes that override these must call the CRoseISC version, or the
  // connection state above stops tracking reality.
  virtual void onConnected();
  virtual bool onShutdown();
  virtual void onDisconnected() override;
  virtual bool onReceived(uint16_t socket_id_, uint16_t& packet_size_, uint8_t* buffer_) override;
  virtual bool onSend(uint16_t socket_id_, uint8_t* _buffer) override;
  virtual bool handlePacket(uint8_t* _buffer) override;

  // For a dropped outbound link: reconnects after ReconnectPacing's wait, and
  // again with a longer one while that fails. For onShutdown(), which then
  // returns false.
  void reconnect_later(const char* peer);
  // Whether this end dialled the link (an accepted link is never reconnected).
  [[nodiscard]] bool is_outbound() const;

 private:
  std::atomic<bool> connected_{false};
  ReconnectPacing reconnect_pacing_;
  std::unique_ptr<asio::steady_timer> reconnect_timer_;
};

}
#endif
