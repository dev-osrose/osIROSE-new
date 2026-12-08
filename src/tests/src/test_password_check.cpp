#include "gtest/gtest.h"

#include "connection.h"
#include "password_check.h"

#include <sqlpp23/core/to_sql_string.h>

#include <string>
#include <string_view>

// The login, char and map servers check a password as
// `password = SHA2(CONCAT(<client password>, salt), 256)`. Until 2026-12 the
// client's password was formatted into that SQL text; now it is a value the
// database driver escapes (mysql_real_escape_string in the MariaDB connector).

namespace {
// Stands in for the connector's context: escapes a quote by doubling it, and
// counts what it was asked to escape.
struct Context {
  int escaped = 0;
  std::string escape(std::string_view s) {
    ++escaped;
    std::string out;
    for (const char c : s) {
      out += c;
      if (c == '\'') out += '\'';
    }
    return out;
  }
};

std::string sql_for(const std::string& password, int* escaped = nullptr) {
  Context context;
  const Core::AccountTable accounts{};
  const auto sql = sqlpp::to_sql_string(context, Core::password_matches(accounts.password, accounts.salt, password));
  if (escaped) *escaped = context.escaped;
  return sql;
}
}  // namespace

TEST(PasswordCheck, ThePasswordGoesThroughTheDriversEscape) {
  int escaped = 0;
  sql_for("hunter2", &escaped);
  EXPECT_EQ(1, escaped);
}

TEST(PasswordCheck, ComparesWithTheSaltedHash) {
  EXPECT_EQ("accounts.password = SHA2(CONCAT('hunter2', accounts.salt), 256)", sql_for("hunter2"));
}

TEST(PasswordCheck, AQuoteInThePasswordStaysInTheLiteral) {
  EXPECT_EQ("accounts.password = SHA2(CONCAT('x'') OR 1=1 -- ', accounts.salt), 256)",
            sql_for("x') OR 1=1 -- "));
}
