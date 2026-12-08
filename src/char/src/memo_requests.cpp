#include "memo_requests.h"

#include "ccharserver.h"
#include "connection.h"
#include "logconsole.h"
#include "memos.h"

namespace {
using RoseCommon::Packet::CliMemo;
using RoseCommon::Packet::SrvMemo;

void tell_count(CCharServer& server, const User& user, int64_t count) {
  auto reply = SrvMemo::create(SrvMemo::RECEIVED_COUNT);
  reply.set_count(static_cast<int16_t>(count));
  server.send_world(user.get_charId(), reply);
}

void log_error(const std::exception& e) {
  if (auto logger = Core::CLog::GetLogger(Core::log_type::GENERAL).lock()) logger->error("Memo database error: {}", e.what());
}
}  // namespace

void Char::memo(const CliMemo& packet, CCharServer& server, User& user) try {
  auto conn = Core::connectionPool.getConnection<Core::Osirose>();
  switch (packet.get_type()) {
    case CliMemo::RECEIVED_COUNT: return tell_count(server, user, Memos::count(conn.get(), user.get_charId()));
    case CliMemo::REQUEST_CONTENT: {
      auto page = Memos::take(conn.get(), user.get_charId());
      if (page.empty()) return;
      auto reply = SrvMemo::create(SrvMemo::CONTENTS);
      reply.set_memos(std::move(page));
      return server.send_world(user.get_charId(), reply);
    }
    case CliMemo::SEND: {
      const auto result = Memos::send(conn.get(), user.get_name(), packet.get_target(), packet.get_message(),
                                      Memos::client_time(std::chrono::system_clock::now()));
      return server.send_world(user.get_charId(), SrvMemo::create(result));
    }
  }
} catch (const std::exception& e) {
  log_error(e);
}

void Char::tell_memo_count(CCharServer& server, const User& user) try {
  auto conn = Core::connectionPool.getConnection<Core::Osirose>();
  if (const auto count = Memos::count(conn.get(), user.get_charId()); count > 0) tell_count(server, user, count);
} catch (const std::exception& e) {
  log_error(e);
}
