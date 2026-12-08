#include "walk_data.h"

#include <array>
#include <cmath>
#include <fstream>
#include <optional>
#include <stdexcept>
#include <string>

namespace {
// Standard base64 with padding; nothing for anything else.
std::optional<std::vector<uint8_t>> decode(const std::string& text) {
  static const auto table = [] {
    std::array<int8_t, 256> t{};
    t.fill(-1);
    const std::string digits = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    for (size_t i = 0; i < digits.size(); ++i) t[static_cast<uint8_t>(digits[i])] = static_cast<int8_t>(i);
    return t;
  }();
  if (text.size() % 4 != 0) return std::nullopt;
  std::vector<uint8_t> out;
  out.reserve(text.size() / 4 * 3);
  for (size_t i = 0; i < text.size(); i += 4) {
    uint32_t n = 0;
    int pad = 0;
    for (size_t j = 0; j < 4; ++j) {
      const char c = text[i + j];
      const bool last = i + 4 == text.size();
      if (c == '=' && last && j >= 2) {
        ++pad;
        n <<= 6;
        continue;
      }
      const auto v = table[static_cast<uint8_t>(c)];
      if (v < 0 || pad) return std::nullopt;
      n = (n << 6) | static_cast<uint32_t>(v);
    }
    out.push_back(static_cast<uint8_t>(n >> 16));
    if (pad < 2) out.push_back(static_cast<uint8_t>(n >> 8));
    if (pad < 1) out.push_back(static_cast<uint8_t>(n));
  }
  return out;
}
}  // namespace

bool WalkData::walkable(uint16_t map, float x, float y) const {
  const auto zone = maps.find(map);
  if (zone == maps.end()) return true;
  if (x < 0 || y < 0) return false;
  // Block rows count down from the map's top; cell rows from the block's top.
  const auto at = std::make_pair(static_cast<int32_t>(x / block), blocks - static_cast<int32_t>(y / block));
  const auto found = zone->second.find(at);
  if (found == zone->second.end()) return false;
  const auto& b = found->second;
  const auto cx = static_cast<size_t>(std::fmod(x, block) / cell);
  const auto from_bottom = static_cast<size_t>(std::fmod(y, block) / cell);
  if (from_bottom + 1 > b.height || cx >= b.width) return false;
  const auto index = (b.height - 1 - from_bottom) * b.width + cx;
  return index < b.cells.size() && b.cells[index] == 0;
}

WalkData walk_from_json(const nlohmann::json& rows) {
  WalkData walk;
  if (!rows.is_array()) return walk;
  for (const auto& row : rows) {
    const auto blocks = row.find("Blocks");
    if (blocks == row.end() || !blocks->is_array() || blocks->empty()) continue;
    auto& zone = walk.maps[row.value("Id", uint16_t{0})];
    for (const auto& b : *blocks) {
      auto cells = decode(b.value("Cells", std::string{}));
      if (!cells) continue;
      zone[{b.value("X", 0), b.value("Y", 0)}] =
          WalkData::Block{b.value("Width", size_t{0}), b.value("Height", size_t{0}), std::move(*cells)};
    }
  }
  return walk;
}

WalkData load_walk(const std::filesystem::path& dir) {
  const auto path = dir / "walk_data.json";
  if (!std::filesystem::exists(path)) return {};
  std::ifstream file(path);
  const auto rows = nlohmann::json::parse(file, nullptr, false);
  if (rows.is_discarded()) throw std::runtime_error("not valid JSON: " + path.string());
  return walk_from_json(rows);
}
