#include "clan_mark.h"

#include <zlib.h>

#include <cstdlib>
#include <vector>

namespace ClanMark {

namespace {
// The BMP's sides and the headers before its pixels.
constexpr int64_t side = 20;
constexpr size_t headers = 14 + 40;

// One gzip member, all of `upload`, of at most `file_max` bytes.
std::optional<std::vector<uint8_t>> gunzip(std::span<const uint8_t> upload) {
  if (upload.empty()) return std::nullopt;
  z_stream z{};
  if (inflateInit2(&z, 15 + 16) != Z_OK) return std::nullopt;  // gzip only
  std::vector<uint8_t> out(file_max + 1);
  z.next_in = const_cast<Bytef*>(upload.data());
  z.avail_in = static_cast<uInt>(upload.size());
  z.next_out = out.data();
  z.avail_out = static_cast<uInt>(out.size());
  const auto result = inflate(&z, Z_FINISH);
  const auto size = z.total_out;
  const bool whole = result == Z_STREAM_END && z.avail_in == 0;  // nothing after the member
  inflateEnd(&z);
  if (!whole || size > file_max) return std::nullopt;
  out.resize(size);
  return out;
}

int64_t le32(std::span<const uint8_t> b, size_t at) {
  return static_cast<int32_t>(b[at] | b[at + 1] << 8 | b[at + 2] << 16 | static_cast<uint32_t>(b[at + 3]) << 24);
}
uint32_t le16(std::span<const uint8_t> b, size_t at) { return b[at] | b[at + 1] << 8; }
}  // namespace

std::optional<uint16_t> checked(std::span<const uint8_t> upload) {
  const auto bmp = gunzip(upload);
  if (!bmp || !is_mark(*bmp)) return std::nullopt;
  return crc16(*bmp);
}

bool is_mark(std::span<const uint8_t> file) {
  // BITMAPFILEHEADER and BITMAPINFOHEADER.
  if (file.size() > file_max || file.size() < headers || file[0] != 'B' || file[1] != 'M') return false;
  const auto width = le32(file, 18), height = le32(file, 22), offset = le32(file, 10);
  const auto bits = le16(file, 28);
  if (le32(file, 14) < 40 || width != side || std::llabs(height) != side || le16(file, 26) != 1) return false;
  if ((bits != 24 && bits != 32) || le32(file, 30) != 0) return false;  // BI_RGB only
  const auto row = (side * bits / 8 + 3) & ~int64_t{3};
  return offset >= static_cast<int64_t>(headers) && offset <= static_cast<int64_t>(file.size()) &&
         static_cast<int64_t>(file.size()) - offset >= row * side;
}

uint16_t crc16(std::span<const uint8_t> data) {
  uint16_t crc = 0;
  for (const auto byte : data) {
    crc ^= byte;
    for (int i = 0; i < 8; ++i) crc = (crc & 1) ? static_cast<uint16_t>((crc >> 1) ^ 0xA001) : static_cast<uint16_t>(crc >> 1);
  }
  return crc;
}

}  // namespace ClanMark
