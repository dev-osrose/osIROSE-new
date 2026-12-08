#include "gtest/gtest.h"

#include "clan_mark.h"
#include "clan_mark_samples.h"

// What a clan mark upload has to be.

using namespace ClanMark;
using namespace ClanMarkSamples;

namespace {
void put32(std::vector<uint8_t>& b, size_t at, uint32_t v) {
  for (int i = 0; i < 4; ++i) b[at + i] = static_cast<uint8_t>(v >> (8 * i));
}
}  // namespace

TEST(ClanMark, TheCrcIsTheClients) {
  const std::string_view check = "123456789";  // CRC-16/ARC's check value
  EXPECT_EQ(0xBB3D, crc16({reinterpret_cast<const uint8_t*>(check.data()), check.size()}));
  EXPECT_EQ(0, crc16({}));
}

TEST(ClanMark, AGzippedMarkIsTakenWithItsOwnCrc) {
  const auto b = bmp();
  EXPECT_TRUE(is_mark(b));
  EXPECT_EQ(crc16(b), checked(gzip(b)));
  auto top_down = b;  // rows top-down: also what the game makes
  put32(top_down, 22, static_cast<uint32_t>(-20));
  EXPECT_TRUE(is_mark(top_down));
}

TEST(ClanMark, AnythingElseIsRefused) {
  const auto b = bmp();
  EXPECT_FALSE(checked(b));  // not gzipped
  EXPECT_FALSE(checked(gzip("\x89PNG\r\n\x1a\n")));
  auto wide = b;
  put32(wide, 18, 21);
  EXPECT_FALSE(checked(gzip(wide)));
  auto rle = b;
  put32(rle, 30, 1);
  EXPECT_FALSE(checked(gzip(rle)));
  EXPECT_FALSE(checked(gzip(std::vector<uint8_t>(b.begin(), b.begin() + 1000))));
  // A bomb: small compressed, far past the cap inflated.
  auto big = b;
  big.resize(1 << 20, 0);
  const auto bomb = gzip(big);
  EXPECT_LT(bomb.size(), 1100u);
  EXPECT_FALSE(checked(bomb));
  // A second member after the first: what the client's zlib would read on into.
  auto two = gzip(b);
  const auto png = gzip("\x89PNG");
  two.insert(two.end(), png.begin(), png.end());
  EXPECT_FALSE(checked(two));
  EXPECT_FALSE(checked({}));
}
