#include "connection.h"

#include "cli_accept_req.h"
#include "srv_accept_reply.h"

#include <cstring>
#include <stdexcept>

Connection::Connection(const std::string& host, uint16_t port) {
  // The servers' certificate is not checked: this is a smoke test of the
  // game protocol, and the stack it runs against uses a throwaway one.
  stream_.set_verify_mode(asio::ssl::verify_none);
  asio::ip::tcp::resolver resolver{io_};
  asio::connect(stream_.lowest_layer(), resolver.resolve(host, std::to_string(port)));
  stream_.handshake(asio::ssl::stream_base::client);
  send(RoseCommon::Packet::CliAcceptReq::create());
  expect<RoseCommon::Packet::SrvAcceptReply>();
}

void Connection::send(const RoseCommon::CRosePacket& packet) {
  const auto size = packet.get_size();
  auto buffer = packet.getPacked();
#ifndef DISABLE_CRYPT
  codec_.encodeClientPacket(buffer.get());
#endif
  asio::write(stream_, asio::buffer(buffer.get(), size));
}

std::vector<uint8_t> Connection::receive() {
  std::vector<uint8_t> buffer(6);
  asio::read(stream_, asio::buffer(buffer));
#ifndef DISABLE_CRYPT
  const uint16_t size = codec_.decodeServerHeader(buffer.data());
#else
  uint16_t size;
  std::memcpy(&size, buffer.data(), sizeof(size));
#endif
  if (size < 6 || size > MAX_PACKET_SIZE) throw std::runtime_error("bad packet header from the server");
  buffer.resize(size);
  if (size > 6) asio::read(stream_, asio::buffer(buffer.data() + 6, size - 6));
#ifndef DISABLE_CRYPT
  if (!codec_.decodeServerBody(buffer.data())) throw std::runtime_error("bad packet body from the server");
#endif
  return buffer;
}
