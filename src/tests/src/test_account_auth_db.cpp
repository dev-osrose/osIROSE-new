#include "gtest/gtest.h"

#include "account_auth.h"
#include "connection.h"
#include "mysqlconnection.h"

#include <spdlog/fmt/fmt.h>

#include <chrono>
#include <cstdlib>
#include <memory>
#include <string>

// Login tokens and the join checks against a real MariaDB with the osirose
// schema. Runs when OSIROSE_TEST_DB_HOST is set (see test_sql_injection_db.cpp
// for the other variables); skipped otherwise.

namespace {
using namespace std::chrono_literals;

std::string env(const char* name, const char* fallback) {
  const char* value = std::getenv(name);
  return value ? value : fallback;
}

class AccountAuthDb : public ::testing::Test {
 protected:
  void SetUp() override {
    if (!std::getenv("OSIROSE_TEST_DB_HOST")) GTEST_SKIP() << "OSIROSE_TEST_DB_HOST not set";
    db = Core::mysqlFactory(env("OSIROSE_TEST_DB_USER", "osirose"), env("OSIROSE_TEST_DB_PASS", "osirose"),
                            env("OSIROSE_TEST_DB_NAME", "osirose"), env("OSIROSE_TEST_DB_HOST", ""),
                            static_cast<unsigned short>(std::stoi(env("OSIROSE_TEST_DB_PORT", "3306"))));
    clean();
    a = account("auth_test_a", "password a");
    b = account("auth_test_b", "password b");
    (*db)(sqlpp::insert_into(sessions).set(sessions.id = session_a, sessions.userid = a));
    (*db)(sqlpp::insert_into(sessions).set(sessions.id = session_b, sessions.userid = b));
  }

  void TearDown() override {
    if (db) clean();
  }

  void clean() {
    (*db)(sqlpp::delete_from(sessions).where(sessions.id == session_a or sessions.id == session_b));
    (*db)(sqlpp::delete_from(accounts).where(accounts.username == "auth_test_a" or accounts.username == "auth_test_b"));
  }

  uint32_t account(const std::string& name, const std::string& password) {
    (*db)(fmt::format("CALL create_account('{}', '{}');", name, password));
    return (*db)(sqlpp::select(accounts.id).from(accounts).where(accounts.username == name)).front().id;
  }

  const Core::AccountTable accounts{};
  const Core::SessionTable sessions{};
  const uint32_t session_a = 900001;
  const uint32_t session_b = 900002;
  uint32_t a = 0;
  uint32_t b = 0;
  std::unique_ptr<sqlpp::mysql::connection> db;
};
}  // namespace

TEST_F(AccountAuthDb, ATokenLogsInOnce) {
  const auto token = Core::create_login_token(*db, a, 10min);
  EXPECT_EQ(a, Core::claim_login_token(*db, token));
  EXPECT_EQ(std::nullopt, Core::claim_login_token(*db, token));
}

TEST_F(AccountAuthDb, AnExpiredTokenDoesNot) {
  const auto token = Core::create_login_token(*db, a, -1min);
  EXPECT_EQ(std::nullopt, Core::claim_login_token(*db, token));
}

TEST_F(AccountAuthDb, AnUnknownTokenDoesNot) {
  Core::create_login_token(*db, a, 10min);
  EXPECT_EQ(std::nullopt, Core::claim_login_token(*db, Core::make_token()));
  EXPECT_EQ(std::nullopt, Core::claim_login_token(*db, "' OR 1=1 -- "));
  EXPECT_EQ(std::nullopt, Core::claim_login_token(*db, ""));
}

TEST_F(AccountAuthDb, ANewTokenReplacesAnUnusedOne) {
  const auto first = Core::create_login_token(*db, a, 10min);
  const auto second = Core::create_login_token(*db, a, 10min);
  EXPECT_EQ(std::nullopt, Core::claim_login_token(*db, first));
  EXPECT_EQ(a, Core::claim_login_token(*db, second));
}

TEST_F(AccountAuthDb, AUsedTokenJoinsItsAccountsSessionOnly) {
  const auto token = Core::create_login_token(*db, a, 10min);
  EXPECT_FALSE(Core::session_token_ok(*db, session_a, token));  // not logged in with yet
  ASSERT_EQ(a, Core::claim_login_token(*db, token));
  EXPECT_TRUE(Core::session_token_ok(*db, session_a, token));
  EXPECT_FALSE(Core::session_token_ok(*db, session_b, token));
  EXPECT_FALSE(Core::session_token_ok(*db, session_a, Core::make_token()));
}

TEST_F(AccountAuthDb, ALoginDropsTheAccountsOlderTokens) {
  const auto first = Core::create_login_token(*db, a, 10min);
  ASSERT_EQ(a, Core::claim_login_token(*db, first));
  const auto second = Core::create_login_token(*db, a, 10min);
  ASSERT_EQ(a, Core::claim_login_token(*db, second));
  EXPECT_FALSE(Core::session_token_ok(*db, session_a, first));
  EXPECT_TRUE(Core::session_token_ok(*db, session_a, second));
}

TEST_F(AccountAuthDb, ARefreshKeepsThatSessionOnly) {
  // Login drops sessions older than 5 minutes; a refresh keeps one alive.
  const auto old = std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now() - 10min);
  (*db)(sqlpp::update(sessions).set(sessions.time = old).where(sessions.id == session_a or sessions.id == session_b));
  Core::refresh_session(*db, session_a);
  const auto time_of = [&](uint32_t id) {
    return (*db)(sqlpp::select(sessions.time).from(sessions).where(sessions.id == id)).front().time;
  };
  EXPECT_GT(time_of(session_a), std::chrono::system_clock::now() - 1min);
  EXPECT_EQ(old, time_of(session_b));
}

TEST_F(AccountAuthDb, JoiningAMapServerRefreshesThatSessionOnly) {
  // After a map change the first ALIVE comes 270 s after the join: the join
  // itself starts a fresh 5 minutes, or the sweep can drop the session first.
  const auto old = std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now() - 4min);
  (*db)(sqlpp::update(sessions).set(sessions.time = old).where(sessions.id == session_a or sessions.id == session_b));
  Core::session_joined_world(*db, session_a, "map", 39522);
  const auto& joined =
      (*db)(sqlpp::select(sessions.time, sessions.worldip, sessions.worldport).from(sessions).where(sessions.id == session_a))
          .front();
  EXPECT_GT(joined.time, std::chrono::system_clock::now() - 1min);
  EXPECT_EQ("map", joined.worldip.value_or(""));
  EXPECT_EQ(39522, joined.worldport.value_or(0));
  EXPECT_EQ(old, (*db)(sqlpp::select(sessions.time).from(sessions).where(sessions.id == session_b)).front().time);
}

TEST_F(AccountAuthDb, APasswordJoinsItsAccountsSessionOnly) {
  EXPECT_TRUE(Core::session_password_ok(*db, session_a, "password a"));
  EXPECT_FALSE(Core::session_password_ok(*db, session_a, "password b"));
  EXPECT_FALSE(Core::session_password_ok(*db, session_b, "password a"));
  EXPECT_FALSE(Core::session_password_ok(*db, 1, "password a"));
}
