#include "gtest/gtest.h"

#include "ccharserver.h"
#include "kit/fake_network.h"

#include <functional>
#include <memory>
#include <mutex>

// A map server says which maps it serves as soon as it has connected. Its
// ISC_SERVER_REGISTER could be handled, on another thread, before the char
// server had put the connection in its list; register_maps looks the
// connection up there, found nothing and registered no maps. Every packet
// for the players on them was dropped from then on (2026-12-08, #356). The
// connection is listed before its first read, and that read is outside the
// list's lock, which register_maps takes.

namespace {
struct FirstRead : FakeNetwork {
  std::function<void()> on_read;
  bool recv_data(uint16_t = 6) override {
    if (on_read) on_read();
    return true;
  }
};

struct Server : CCharServer {
  Server() : CCharServer(true) {}
  using CCharServer::OnAccepted;
};
}  // namespace

TEST(CharIscAccept, AServerIsListedBeforeItsFirstRead) {
  Server server;
  auto socket = std::make_unique<FirstRead>();
  bool listed = false;
  socket->on_read = [&] {
    std::unique_lock<std::mutex> lock(server.GetISCListMutex(), std::try_to_lock);
    listed = lock.owns_lock() && !server.GetISCList().empty();
  };
  server.OnAccepted(std::move(socket));
  EXPECT_TRUE(listed);
}
