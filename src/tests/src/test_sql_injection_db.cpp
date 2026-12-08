#include "gtest/gtest.h"

#include "account_auth.h"
#include "connection.h"
#include "mysqlconnection.h"
#include "password_check.h"

#include <spdlog/fmt/fmt.h>

#include <cstdlib>
#include <memory>
#include <string>

// The login's SQL against a real MariaDB with the osirose schema. Runs when
// OSIROSE_TEST_DB_HOST is set (OSIROSE_TEST_DB_PORT, _USER, _PASS, _NAME
// default to 3306, osirose, osirose, osirose); skipped otherwise.

namespace {
std::string env(const char* name, const char* fallback) {
  const char* value = std::getenv(name);
  return value ? value : fallback;
}

class SqlInjectionDb : public ::testing::Test {
 protected:
  void SetUp() override {
    if (!std::getenv("OSIROSE_TEST_DB_HOST")) GTEST_SKIP() << "OSIROSE_TEST_DB_HOST not set";
    db = Core::mysqlFactory(env("OSIROSE_TEST_DB_USER", "osirose"), env("OSIROSE_TEST_DB_PASS", "osirose"),
                            env("OSIROSE_TEST_DB_NAME", "osirose"), env("OSIROSE_TEST_DB_HOST", ""),
                            static_cast<unsigned short>(std::stoi(env("OSIROSE_TEST_DB_PORT", "3306"))));
  }

  void TearDown() override {
    if (db) (*db)(sqlpp::delete_from(accounts).where(accounts.username == user));
  }

  // As the login server does with createAccountOnFail.
  void create_account(const std::string& password) {
    (*db)(sqlpp::delete_from(accounts).where(accounts.username == user));
    Core::create_account(*db, user, password);
  }

  int logins(const std::string& password) {
    int rows = 0;
    for (const auto& row : (*db)(sqlpp::select(accounts.id).from(accounts).where(
             accounts.username == user and Core::password_matches(accounts.password, accounts.salt, password)))) {
      (void)row;
      ++rows;
    }
    return rows;
  }

  const Core::AccountTable accounts{};
  // A backslash before a quote: the old escapeData (gone since) turned it
  // into an escaped backslash and a bare quote that ended the literal.
  const std::string user = "t\\'inj_%;";
  std::unique_ptr<sqlpp::mysql::connection> db;
};
}  // namespace

TEST_F(SqlInjectionDb, AnAccountNameIsStoredAsTyped) {
  create_account("secret");
  int rows = 0;
  for (const auto& row : (*db)(sqlpp::select(accounts.username).from(accounts).where(accounts.username == user))) {
    EXPECT_EQ(user, row.username);
    ++rows;
  }
  EXPECT_EQ(1, rows);
}

TEST_F(SqlInjectionDb, TheRightPasswordLogsIn) {
  create_account("pw\\' OR 1=1 -- ");
  EXPECT_EQ(1, logins("pw\\' OR 1=1 -- "));
}

TEST_F(SqlInjectionDb, AnInjectedPasswordDoesNot) {
  create_account("secret");
  EXPECT_EQ(0, logins("x' OR '1'='1"));
  EXPECT_EQ(0, logins("x\\') OR 1=1 -- "));
  EXPECT_EQ(0, logins("x', salt), 256) OR 1=1 -- "));
}
