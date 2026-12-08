#pragma once

#include <sqlpp23/mysql/mysql.h>

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>

// Who an account is: by password, or by a one-time login token
// (`LoginServer --make-token USER`). Login uses them before it opens a
// session; the char and map servers check a joining session with them.
namespace Core {

// 64 hex characters from the system's random source.
std::string make_token();

// A new login token for `account`, valid for `valid`. Only its hash is
// stored; the account's unused tokens are dropped.
std::string create_login_token(sqlpp::mysql::connection& db, uint32_t account, std::chrono::minutes valid);

// The account of an unused, unexpired token, which this uses up (and drops
// the account's other tokens); nullopt for any other token.
std::optional<uint32_t> claim_login_token(sqlpp::mysql::connection& db, const std::string& token);

// A new account (login's createAccountOnFail) with this password, salted and
// hashed as the original's create_account did; false when the name is taken.
bool create_account(sqlpp::mysql::connection& db, const std::string& name, const std::string& password);

// True when session `session` belongs to the account with this password.
bool session_password_ok(sqlpp::mysql::connection& db, uint32_t session, const std::string& password);

// True when session `session` belongs to the account that logged in with this token.
bool session_token_ok(sqlpp::mysql::connection& db, uint32_t session, const std::string& token);

// Marks session `session` as alive now, so the stale-session sweep keeps it.
void refresh_session(sqlpp::mysql::connection& db, uint32_t session);

// Session `session` is now in the world at ip:port, alive now: a map change
// starts a fresh 5 minutes until the first ALIVE on the new map.
void session_joined_world(sqlpp::mysql::connection& db, uint32_t session, const std::string& ip, uint16_t port);

}  // namespace Core
