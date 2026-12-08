#include "gtest/gtest.h"

#include "memos.h"

// Memos' rules away from the database: the client's clock, and a page cut
// to what one packet holds.

namespace {
Memos::Memo memo(size_t text_bytes) {
  Memos::Memo m;
  m.set_date(1).set_source("Ann").set_message(std::string(text_bytes, 'x'));
  return m;
}
}  // namespace

TEST(Memos, TheClientsClockStartsIn2000) {
  using namespace std::chrono;
  EXPECT_EQ(0u, Memos::client_time(sys_days{2000y / January / 1}));
  EXPECT_EQ(86'400u + 61u, Memos::client_time(sys_days{2000y / January / 2} + 61s));
}

TEST(Memos, APageIsCutToOnePacket) {
  EXPECT_EQ(5u, Memos::fit({memo(10), memo(10), memo(10), memo(10), memo(10)}).size());
  // 4 + 4 + 1 + 800 + 1 bytes each: two fit in 0x7FF with the header.
  EXPECT_EQ(2u, Memos::fit({memo(800), memo(800), memo(800)}).size());
  EXPECT_TRUE(Memos::fit({}).empty());
}
