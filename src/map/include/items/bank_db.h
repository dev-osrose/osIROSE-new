#pragma once

#include "items/bank.h"

#include <sqlpp23/mysql/mysql.h>

#include <optional>

// Banks in the database (`bank`, `storage`): one row per account, held by
// one of its characters at a time (`holder`). A holder that is on no map
// (no session names it) has let go.
namespace Items {
// Takes `account`'s bank for `holder` and reads it; none while another
// character on a map holds it. An account without one gets an empty bank.
std::optional<BankRows> claim_bank(sqlpp::mysql::connection&, uint32_t account, uint32_t holder);
// Writes the bank, if `holder` holds it; whether it did.
bool write_bank(sqlpp::mysql::connection&, uint32_t account, uint32_t holder, const BankRows&);
// A BankStore on the map server's database connections.
BankStore database_banks();
}  // namespace Items
