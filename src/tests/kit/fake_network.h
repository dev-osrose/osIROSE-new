#pragma once

#include "crosecrypt.h"
#include "crosepacket.h"
#include "inetwork.h"

#include <cstring>
#include <functional>
#include <memory>
#include <string>
#include <vector>

// A socket with no network: what is sent is kept (as plain packets: the
// encoding happens in OnSend, which a real socket calls just before the
// write), frames are delivered as a peer would send them, and dispatched
// work runs at once or, when `hold` is set, when the test says.
class FakeNetwork : public Core::INetwork {
 public:
  std::string ip;
  uint16_t port = 0;
  bool connected = false;
  bool shut_down = false;
  bool hold = false;
  int resets = 0;  // reads started over (a frame done or refused)
  std::vector<std::vector<uint8_t>> sent;
  std::vector<std::function<void()>> held;

  bool init(std::string _ip, uint16_t _port) override {
    ip = std::move(_ip);
    port = _port;
    return true;
  }
  bool shutdown(bool = false) override {
    shut_down = true;
    return true;
  }
  bool connect() override { return connected = true; }
  bool listen() override { return true; }
  bool reconnect() override { return true; }
  bool disconnect() override { return true; }
  bool is_active() const override { return !shut_down; }
  void set_active(bool active) override { shut_down = !active; }
#ifdef USE_SSL
  bool enable_ssl_client(const Core::SslClientConfig&) override { return true; }
#endif
  bool send_data(std::unique_ptr<uint8_t[]> buffer) override {
    const auto size = RoseCommon::CRosePacket::size(buffer.get());
    sent.emplace_back(buffer.get(), buffer.get() + size);
    return true;
  }
  bool recv_data(uint16_t = 6) override { return true; }
  void reset_internal_buffer() override { ++resets; }
  void dispatch(std::function<void()> handler) override {
    if (hold) held.push_back(std::move(handler));
    else handler();
  }

  // The packet types sent, in order.
  std::vector<uint16_t> sent_types() const {
    std::vector<uint16_t> types;
    for (const auto& frame : sent) types.push_back(static_cast<uint16_t>(RoseCommon::CRosePacket::type(frame.data())));
    return types;
  }

  // `frame` as the client sends it (from_server: as a server does), in the
  // two reads a socket makes: the header, then the rest.
  void deliver(std::vector<uint8_t> frame, bool from_server = false) {
    frame.resize(std::max<size_t>(frame.size(), MAX_PACKET_SIZE + 1));
    static RoseCommon::PacketCodec codec;  // slow to build
    if (from_server) codec.encodeServerPacket(frame.data());
    else codec.encodeClientPacket(frame.data());
    uint16_t size = 6;
    if (!OnReceived(0, size, frame.data()) || size <= 6) return;
    OnReceived(0, size, frame.data());
  }

  template <typename Packet>
  void deliver(const Packet& packet, bool from_server = false) {
    std::vector<uint8_t> frame;
    packet.write_to_vector(frame);
    deliver(std::move(frame), from_server);
  }
};
