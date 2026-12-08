#include "account_auth.h"

#include "connection.h"
#include "password_check.h"

#include <sqlpp23/core/basic/parameterized_verbatim.h>
#include <sqlpp23/core/basic/verbatim.h>

#include <random>

namespace Core {
namespace {
// SHA2(text, 256), by the database (the text goes in as an escaped value).
std::string hash_of(sqlpp::mysql::connection& db, const std::string& text) {
  const auto hash = sqlpp::parameterized_verbatim<sqlpp::text>("SHA2(", text, ", 256)").as(sqlpp::alias::a);
  return std::string{db(sqlpp::select(hash)).front().a.value_or("")};
}
}  // namespace

std::string make_token() {
  static thread_local std::random_device random;  // the system's random source (getrandom on Linux)
  std::uniform_int_distribution<int> nibble(0, 15);
  std::string token(64, '0');
  for (auto& c : token) c = "0123456789abcdef"[nibble(random)];
  return token;
}

std::string create_login_token(sqlpp::mysql::connection& db, uint32_t account, std::chrono::minutes valid) {
  const LoginTokenTable tokens{};
  db(sqlpp::delete_from(tokens).where(tokens.accountId == account and tokens.used == 0));
  auto token = make_token();
  db(sqlpp::insert_into(tokens).set(tokens.tokenHash = hash_of(db, token), tokens.accountId = account,
                                    tokens.expiresAt = std::chrono::floor<std::chrono::seconds>(
                                        std::chrono::system_clock::now() + valid)));
  return token;
}

std::optional<uint32_t> claim_login_token(sqlpp::mysql::connection& db, const std::string& token) {
  const LoginTokenTable tokens{};
  const auto hash = hash_of(db, token);
  // One statement marks it, so two logins with the same token cannot both win.
  if (db(sqlpp::update(tokens)
             .set(tokens.used = 1)
             .where(tokens.tokenHash == hash and tokens.used == 0 and
                    tokens.expiresAt > std::chrono::system_clock::now()))
          .affected_rows != 1) {
    return std::nullopt;
  }
  const uint32_t account =
      db(sqlpp::select(tokens.accountId).from(tokens).where(tokens.tokenHash == hash)).front().accountId;
  db(sqlpp::delete_from(tokens).where(tokens.accountId == account and tokens.tokenHash != hash));
  return account;
}

bool session_password_ok(sqlpp::mysql::connection& db, uint32_t session, const std::string& password) {
  const AccountTable accounts{};
  const SessionTable sessions{};
  return !db(sqlpp::select(sessions.id)
                 .from(sessions.join(accounts).on(sessions.userid == accounts.id))
                 .where(sessions.id == session and password_matches(accounts.password, accounts.salt, password)))
              .empty();
}

bool session_token_ok(sqlpp::mysql::connection& db, uint32_t session, const std::string& token) {
  const LoginTokenTable tokens{};
  const SessionTable sessions{};
  const auto hash = hash_of(db, token);
  return !db(sqlpp::select(sessions.id)
                 .from(sessions.join(tokens).on(sessions.userid == tokens.accountId))
                 .where(sessions.id == session and tokens.tokenHash == hash and tokens.used == 1))
              .empty();
}

void refresh_session(sqlpp::mysql::connection& db, uint32_t session) {
  const SessionTable sessions{};
  db(sqlpp::update(sessions).set(sessions.time = std::chrono::system_clock::now()).where(sessions.id == session));
}

void session_joined_world(sqlpp::mysql::connection& db, uint32_t session, const std::string& ip, uint16_t port) {
  const SessionTable sessions{};
  db(sqlpp::update(sessions)
         .set(sessions.worldip = ip, sessions.worldport = port, sessions.time = std::chrono::system_clock::now())
         .where(sessions.id == session));
}

bool create_account(sqlpp::mysql::connection& db, const std::string& name, const std::string& password) {
  const AccountTable accounts{};
  if (!db(sqlpp::select(accounts.id).from(accounts).where(accounts.username == name)).empty()) return false;
  const auto salt = std::string{
      db(sqlpp::select(sqlpp::verbatim<sqlpp::text>("create_salt()").as(sqlpp::alias::a))).front().a.value_or("")};
  db(sqlpp::insert_into(accounts).set(accounts.username = name, accounts.password = hash_of(db, password + salt),
                                      accounts.salt = salt));
  return true;
}

}  // namespace Core
