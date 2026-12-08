#pragma once

#include <zlib.h>

#include <cstdint>
#include <cstring>
#include <string_view>
#include <vector>

// Clan marks for the tests: a 20 x 20, 24-bit BMP of one color, as the game
// makes them, and gzip as the client uploads them.
namespace ClanMarkSamples {

inline void le(std::vector<uint8_t>& b, uint32_t v, int bytes) {
  for (int i = 0; i < bytes; ++i) b.push_back(static_cast<uint8_t>(v >> (8 * i)));
}

inline std::vector<uint8_t> bmp() {
  std::vector<uint8_t> b{'B', 'M'};
  le(b, 1254, 4), le(b, 0, 4), le(b, 54, 4);                // file header
  le(b, 40, 4), le(b, 20, 4), le(b, 20, 4), le(b, 1, 2);   // size, width, height, planes
  le(b, 24, 2), le(b, 0, 4), le(b, 1200, 4);               // bits, BI_RGB, image size
  le(b, 2835, 4), le(b, 2835, 4), le(b, 0, 4), le(b, 0, 4);
  b.resize(b.size() + 1200, 0x40);
  return b;
}

inline std::vector<uint8_t> gzip(const std::vector<uint8_t>& data) {
  z_stream z{};
  deflateInit2(&z, Z_BEST_COMPRESSION, Z_DEFLATED, 15 + 16, 8, Z_DEFAULT_STRATEGY);
  std::vector<uint8_t> out(deflateBound(&z, static_cast<uLong>(data.size())) + 32);
  z.next_in = const_cast<Bytef*>(data.data());
  z.avail_in = static_cast<uInt>(data.size());
  z.next_out = out.data();
  z.avail_out = static_cast<uInt>(out.size());
  deflate(&z, Z_FINISH);
  out.resize(z.total_out);
  deflateEnd(&z);
  return out;
}

inline std::vector<uint8_t> gzip(std::string_view text) { return gzip(std::vector<uint8_t>(text.begin(), text.end())); }

}  // namespace ClanMarkSamples
