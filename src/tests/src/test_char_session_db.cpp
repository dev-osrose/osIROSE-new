#include "gtest/gtest.h"

#include "ccharclient.h"
#include "connection.h"
#include "mysqlconnection.h"

#include <spdlog/fmt/fmt.h>

#include <chrono>
#include <cstdlib>
#include <functional>
#include <string>

// A world (char) link keeps its session: at character select the client sends
// nothing, and the LoginServer's sweep dropped a session older than 5
// minutes, so Start after a wait was refused. Runs when OSIROSE_TEST_DB_HOST
// is set (see test_sql_injection_db.cpp); skipped otherwise.

namespace {
using namespace std::chrono_literals;

std::string env(const char* name, const char* fallback) {
  const char* value = std::getenv(name);
  return value ? value : fallback;
}

struct Probe : CCharClient {
  using State = CCharClient::eSTATE;  // not `using CCharClient::eSTATE`: MSVC still checks the base's access
  Probe(State state, uint32_t session) {
    loginState_ = state;
    sessionId_ = session;
  }
};

class CharSessionDb : public ::testing::Test {
 protected:
  void SetUp() override {
    if (!std::getenv("OSIROSE_TEST_DB_HOST")) GTEST_SKIP() << "OSIROSE_TEST_DB_HOST not set";
    const auto connect = std::bind(Core::mysqlFactory, env("OSIROSE_TEST_DB_USER", "osirose"),
                                   env("OSIROSE_TEST_DB_PASS", "osirose"), env("OSIROSE_TEST_DB_NAME", "osirose"),
                                   env("OSIROSE_TEST_DB_HOST", ""),
                                   static_cast<unsigned short>(std::stoi(env("OSIROSE_TEST_DB_PORT", "3306"))));
    Core::connectionPool.addConnector<Core::Osirose>(connect);
    db = connect();
    clean();
    (*db)(fmt::format("CALL create_account('{}', '{}');", "char_session_test", "password"));
    const auto user = (*db)(sqlpp::select(accounts.id).from(accounts).where(accounts.username == "char_session_test"));
    for (const auto id : {session_a, session_b}) {
      (*db)(sqlpp::insert_into(sessions).set(sessions.id = id, sessions.userid = user.front().id, sessions.time = old));
    }
  }

  void TearDown() override {
    if (db) clean();
  }

  void clean() {
    (*db)(sqlpp::delete_from(sessions).where(sessions.id == session_a or sessions.id == session_b));
    (*db)(sqlpp::delete_from(accounts).where(accounts.username == "char_session_test"));
  }

  bool fresh(uint32_t session) {
    return (*db)(sqlpp::select(sessions.time).from(sessions).where(sessions.id == session)).front().time >
           std::chrono::system_clock::now() - 1min;
  }

  const Core::AccountTable accounts{};
  const Core::SessionTable sessions{};
  const uint32_t session_a = 900011;
  const uint32_t session_b = 900012;
  const std::chrono::system_clock::time_point old =
      std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now() - 4min);
  std::unique_ptr<sqlpp::mysql::connection> db;
};
}  // namespace

TEST_F(CharSessionDb, ALoggedInWorldLinkKeepsItsSession) {
  Probe client(Probe::State::LOGGEDIN, session_a);
  client.tick();
  EXPECT_TRUE(fresh(session_a));
}

TEST_F(CharSessionDb, EveryClientKeepsItsOwn) {
  Probe a(Probe::State::LOGGEDIN, session_a);
  Probe b(Probe::State::LOGGEDIN, session_b);
  a.tick();
  b.tick();
  EXPECT_TRUE(fresh(session_a));
  EXPECT_TRUE(fresh(session_b));
}

TEST_F(CharSessionDb, NotBeforeTheJoin) {
  Probe client(Probe::State::DEFAULT, session_a);
  client.tick();
  EXPECT_FALSE(fresh(session_a));
}
