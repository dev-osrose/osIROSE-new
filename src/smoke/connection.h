#pragma once

#include "crosecrypt.h"
#include "crosepacket.h"

#include <asio.hpp>
#include <asio/ssl.hpp>

#include <cstdint>
#include <string>
#include <vector>

// One TLS connection to a server, used in lock step: send a request, then wait
// for the reply. Packets are framed and encrypted as the game client does.
class Connection {
 public:
  // Connects and does the accept handshake every server wants first.
  Connection(const std::string& host, uint16_t port);

  void send(const RoseCommon::CRosePacket& packet);

  // The next packet of this type; the ones before it are skipped.
  template <typename Packet>
  Packet expect() {
    for (;;) {
      const auto buffer = receive();
      if (RoseCommon::CRosePacket::type(buffer.data()) == Packet::PACKET_ID) return Packet::create(buffer.data());
    }
  }

 private:
  std::vector<uint8_t> receive();

  asio::io_context io_;
  asio::ssl::context tls_{asio::ssl::context::tls_client};
  asio::ssl::stream<asio::ip::tcp::socket> stream_{io_, tls_};
  RoseCommon::PacketCodec codec_;
};
