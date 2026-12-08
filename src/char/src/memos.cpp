#include "memos.h"

#include "chat_line.h"
#include "connection.h"

namespace Memos {
using RoseCommon::Packet::SrvMemo;

namespace {
// The header and the reply's type byte.
constexpr size_t packet_base = 7;

size_t size_of(const Memo& memo) { return 4 + memo.get_source().size() + 1 + memo.get_message().size() + 1; }
}  // namespace

uint32_t client_time(std::chrono::system_clock::time_point now) {
  using namespace std::chrono;
  return static_cast<uint32_t>(duration_cast<seconds>(now - sys_days{2000y / January / 1}).count());
}

std::vector<Memo> fit(std::vector<Memo> page) {
  size_t size = packet_base;
  for (size_t i = 0; i < page.size(); ++i) {
    size += size_of(page[i]);
    if (size > max_packet && i > 0) {
      page.resize(i);
      break;
    }
  }
  return page;
}

int64_t count(sqlpp::mysql::connection& db, uint32_t who) {
  const Core::MemoTable memos{};
  return db(sqlpp::select(sqlpp::count(memos.id).as(sqlpp::alias::a)).from(memos).where(memos.charId == who))
      .front()
      .a;
}

std::vector<Memo> take(sqlpp::mysql::connection& db, uint32_t who) {
  const Core::MemoTable memos{};
  std::vector<Memo> page;
  std::vector<uint32_t> ids;
  for (const auto& row : db(sqlpp::select(memos.id, memos.date, memos.sender, memos.message)
                                .from(memos)
                                .where(memos.charId == who)
                                .order_by(memos.id.asc())
                                .limit(page_size))) {
    Memo memo;
    memo.set_date(static_cast<uint32_t>(row.date)).set_source(std::string{row.sender});
    memo.set_message(std::string{row.message});
    page.push_back(std::move(memo));
    ids.push_back(static_cast<uint32_t>(row.id));
  }
  page = fit(std::move(page));
  ids.resize(page.size());
  if (!ids.empty()) db(sqlpp::delete_from(memos).where(memos.id.in(ids)));
  return page;
}

Reply send(sqlpp::mysql::connection& db, const std::string& sender, const std::string& target,
           const std::string& text, uint32_t date) {
  if (target.empty()) return SrvMemo::INVALID_TARGET;
  if (text.empty()) return SrvMemo::INVALID_CONTENT;
  const Core::CharacterTable characters{};
  const auto found = db(sqlpp::select(characters.id).from(characters).where(characters.name == target));
  if (found.empty()) return SrvMemo::NOT_EXIST;
  const uint32_t to = found.front().id;
  if (count(db, to) >= max_kept) return SrvMemo::INBOX_FULL;
  const Core::MemoTable memos{};
  db(sqlpp::insert_into(memos).set(memos.charId = to, memos.date = date, memos.sender = sender,
                                   memos.message = Chat::cut(text, max_text)));
  return SrvMemo::SEND_OK;
}

}  // namespace Memos
