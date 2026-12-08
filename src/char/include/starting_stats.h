#pragma once

#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>

namespace CharacterDb {

// The stats a new character of a race starts with (the game's
// INIT_AVATAR.STB).
struct StartingStats {
  uint16_t str, dex, int_, con, charm, sense;
  uint32_t zuly = 0;  // column 44 (AVATAR_MONEY)
};

using StartingTable = std::map<uint8_t, StartingStats>;

// The races' rows of the converter's init_avatar.json in `dir`, whose first
// six values are STR, DEX, INT, CON, CHARM and SENSE; empty without the file.
StartingTable load_starting_stats(const std::filesystem::path& dir);

// Race `race`'s row, if the table has one.
std::optional<StartingStats> starting_stats(const StartingTable& table, uint8_t race);

}  // namespace CharacterDb
