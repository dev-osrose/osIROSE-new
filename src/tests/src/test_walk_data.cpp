#include "gtest/gtest.h"

#include "walk_data.h"

#include <string>

// walk_data.json: where monsters may walk.

namespace {
std::string base64(const std::vector<uint8_t>& bytes) {
  static const char* digits = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string out;
  for (size_t i = 0; i < bytes.size(); i += 3) {
    const uint32_t n = (uint32_t{bytes[i]} << 16) | (i + 1 < bytes.size() ? uint32_t{bytes[i + 1]} << 8 : 0) |
                       (i + 2 < bytes.size() ? bytes[i + 2] : 0);
    out += digits[(n >> 18) & 63];
    out += digits[(n >> 12) & 63];
    out += i + 1 < bytes.size() ? digits[(n >> 6) & 63] : '=';
    out += i + 2 < bytes.size() ? digits[n & 63] : '=';
  }
  return out;
}

// Map 20: block (32, 32) all walkable but cell (1, 2); map 21: a block with
// no cell walkable; map 22: no blocks.
WalkData data() {
  std::vector<uint8_t> open(32 * 32, 0);
  open[2 * 32 + 1] = 1;
  const std::vector<uint8_t> shut(32 * 32, 1);
  const auto block = [](const std::string& cells) {
    return R"({"X": 32, "Y": 32, "Width": 32, "Height": 32, "Cells": ")" + cells + R"("})";
  };
  return walk_from_json(nlohmann::json::parse(R"([{"Id": 20, "Blocks": [)" + block(base64(open)) +
                                              R"(]}, {"Id": 21, "Blocks": [)" + block(base64(shut)) +
                                              R"(]}, {"Id": 22, "Blocks": []}])"));
}
}  // namespace

TEST(WalkData, ACellIsWalkableWhenItsByteIsZero) {
  const auto walk = data();
  // Block row 32 is world y 512000 to 528000; the file's cell row 2 is the
  // third from its top.
  const float block = 32 * WalkData::block;
  const float top = block + WalkData::block;
  EXPECT_TRUE(walk.walkable(20, block + 10, block + 10));
  EXPECT_FALSE(walk.walkable(20, block + 1.5f * WalkData::cell, top - 2.5f * WalkData::cell));
  EXPECT_TRUE(walk.walkable(20, block + 1.5f * WalkData::cell, top - 3.5f * WalkData::cell));
  EXPECT_TRUE(walk.walkable(20, block + 1.5f * WalkData::cell, block + 2.5f * WalkData::cell));
  EXPECT_FALSE(walk.walkable(21, block + 10, block + 10));
}

TEST(WalkData, ABlockWithoutDataIsBlockedAMapWithoutAnyIsNot) {
  const auto walk = data();
  EXPECT_FALSE(walk.walkable(20, 10 * WalkData::block, 10 * WalkData::block));
  EXPECT_FALSE(walk.walkable(20, -1, 10));
  EXPECT_TRUE(walk.walkable(22, 10 * WalkData::block, 10 * WalkData::block));
  EXPECT_TRUE(walk.walkable(99, 10, 10));
}

TEST(WalkData, TheExportLoads) {
  const char* dir = std::getenv("ROSE_DATA_DIR");
  if (!dir) GTEST_SKIP() << "ROSE_DATA_DIR not set";
  const auto walk = load_walk(dir);
  EXPECT_GT(walk.maps.size(), 10u);
  // Junon Polis (map 2), at its start point, is walkable ground.
  EXPECT_TRUE(walk.walkable(2, 558192, 513163));
}
