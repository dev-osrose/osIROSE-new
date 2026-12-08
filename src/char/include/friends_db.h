#pragma once

#include "messenger.h"

#include <sqlpp23/mysql/mysql.h>

#include <vector>

// Friends lists in the database (friends: one row per character and friend
// on its list).
namespace FriendsDb {

// `who`'s list: each friend's name, and whether it lists `who` back.
std::vector<Messenger::Friend> load(sqlpp::mysql::connection& db, Messenger::CharId who);

// A pair of friends added (both rows), or a friend taken off one's list.
void apply(sqlpp::mysql::connection& db, const Messenger::Effect& effect);

}  // namespace FriendsDb
