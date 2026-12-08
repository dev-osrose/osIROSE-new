#pragma once

#include "srv_memo.h"

#include <sqlpp23/mysql/mysql.h>

#include <chrono>
#include <cstdint>
#include <string>
#include <vector>

// Memos (the original's CWS_ThreadSQL::Proc_cli_MEMO and tblWS_MEMO): left
// for a character by name, online or not; its client asks how many it has
// after login and then for them, a page at a time, and each one sent is
// deleted (the client keeps them in a file of its own).
namespace Memos {

using Reply = RoseCommon::Packet::SrvMemo::MemoReply;
using Memo = RoseCommon::Packet::SrvMemo::Memo;

// The most memos kept for a character (MAX_RECV_MEMO_CNT).
constexpr int64_t max_kept = 50;
// The most memos sent for one request (the original's TOP 5).
constexpr size_t page_size = 5;
// The longest memo kept (bytes): the client's box takes 200 characters.
constexpr size_t max_text = 800;
// The client's largest packet (MAX_PACKET_SIZE).
constexpr size_t max_packet = 0x7FF;

// The client's time: seconds since 2000-01-01.
uint32_t client_time(std::chrono::system_clock::time_point now);
// The start of `page` that fits one PAKCC_MEMO (at least one memo).
std::vector<Memo> fit(std::vector<Memo> page);

// How many memos `who` has.
int64_t count(sqlpp::mysql::connection& db, uint32_t who);
// `who`'s oldest memos that fit one packet, deleted.
std::vector<Memo> take(sqlpp::mysql::connection& db, uint32_t who);
// A memo from `sender` to the character named `target`, at `date`.
Reply send(sqlpp::mysql::connection& db, const std::string& sender, const std::string& target,
           const std::string& text, uint32_t date);

}  // namespace Memos
