#pragma once

#include <sqlpp23/mysql/mysql.h>

#include "beginner_spots.h"
#include "starting_stats.h"

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

// The character server's writes, as typed statements: the client's strings
// reach MariaDB only as values the driver escapes.
namespace CharacterDb {

// A new character with the original's starting gear and skills, its race's
// starting stats and zuly (the table's defaults without them), at `start`
// (the table's default place without one); false when the name is taken.
bool create(sqlpp::mysql::connection& db, uint32_t account, const std::string& name, uint8_t race, uint8_t face,
            uint8_t hair, uint8_t stone, std::optional<StartingStats> stats = std::nullopt,
            std::optional<Spot> start = std::nullopt);

// Deletes `account`'s character `name` after `delay` (0: at once), or
// cancels a pending delete when `delay` is nullopt; false (nothing changed)
// when a clan's master is to be deleted.
bool set_delete_time(sqlpp::mysql::connection& db, uint32_t account, const std::string& name,
                     std::optional<std::chrono::seconds> delay);

// Deletes for good `account`'s characters whose delete time has passed, each
// with all its rows or not at all; never a clan's master. The ids deleted.
std::vector<uint32_t> purge_due(sqlpp::mysql::connection& db, uint32_t account);

// Looks the client's create screen offers (SystemFunc.lua's
// SC_AddSelectItem4CreateAvatar): another client could pick a race, face or
// hair the game has no model for.
bool valid_looks(uint8_t race, uint8_t face, uint8_t hair, uint8_t stone);
// A name of 1 to 20 characters (UTF-8), with no whitespace, control or
// hidden characters (that show as nothing or turn the text around, so a name
// can look like another's or like none), and not one the server speaks as.
bool valid_name(const std::string& name);

// The character id in the client's list slot `slot`, if there is one.
std::optional<uint32_t> in_slot(const std::vector<uint32_t>& characters, uint8_t slot);
}  // namespace CharacterDb
