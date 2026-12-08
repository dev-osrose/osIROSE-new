#pragma once

#include "clans.h"

#include <sqlpp23/mysql/mysql.h>

// Clans in the database: list_clan, and each member's clanid, clan_rank and
// clan_contribution on characters (the character server writes those; the
// maps only read them).
namespace ClansDb {

// The clan of `who` with all its members, or none.
std::optional<Clans::Clan> load(sqlpp::mysql::connection& db, Clans::CharId who);
// A new clan of `name` with `who` its master; none when the name is taken.
std::optional<Clans::Clan> found(sqlpp::mysql::connection& db, const Clans::Effect& found);
// A join, a leave, a new rank, new texts, a clan disbanded.
void apply(sqlpp::mysql::connection& db, const Clans::Effect& effect);
// A mark upload kept at `now` (seconds since 1970), unless the last was
// uploaded less than a cooldown before.
Clans::Marking set_mark(sqlpp::mysql::connection& db, const Clans::Effect& mark, int64_t now);
// A clan's uploaded mark, as its master sent it.
std::optional<std::vector<uint8_t>> mark_of(sqlpp::mysql::connection& db, Clans::ClanId clan);

}  // namespace ClansDb
