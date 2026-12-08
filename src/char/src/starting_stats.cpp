#include "starting_stats.h"

#include "json.hpp"

#include <algorithm>
#include <fstream>
#include <limits>
#include <stdexcept>

namespace CharacterDb {
namespace {
constexpr size_t stat_count = 6;
constexpr size_t zuly_column = 44;  // AVATAR_MONEY

uint16_t stat(const nlohmann::json& value) {
  if (!value.is_number()) return 0;
  return static_cast<uint16_t>(std::clamp<double>(value.get<double>(), 0, std::numeric_limits<uint16_t>::max()));
}
}  // namespace

StartingTable load_starting_stats(const std::filesystem::path& dir) {
  StartingTable table;
  std::ifstream file(dir / "init_avatar.json");
  if (!file) return table;
  try {
    for (const auto& row : nlohmann::json::parse(file)) {
      const auto& values = row.value("Values", nlohmann::json::array());
      if (!row.value("Id", nlohmann::json()).is_number() || !values.is_array() || values.size() < stat_count) continue;
      auto& stats = table[static_cast<uint8_t>(row["Id"].get<int>())];
      stats = {stat(values[0]), stat(values[1]), stat(values[2]), stat(values[3]), stat(values[4]), stat(values[5])};
      if (values.size() > zuly_column && values[zuly_column].is_number()) {
        stats.zuly = static_cast<uint32_t>(
            std::clamp<double>(values[zuly_column].get<double>(), 0, std::numeric_limits<uint32_t>::max()));
      }
    }
  } catch (const nlohmann::json::exception& e) {
    throw std::runtime_error((dir / "init_avatar.json").string() + ": " + e.what());
  }
  return table;
}

std::optional<StartingStats> starting_stats(const StartingTable& table, uint8_t race) {
  const auto it = table.find(race);
  if (it == table.end()) return std::nullopt;
  return it->second;
}

}  // namespace CharacterDb
