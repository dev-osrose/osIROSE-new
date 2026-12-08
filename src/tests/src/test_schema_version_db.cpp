#include "gtest/gtest.h"

#include "mysqlconnection.h"
#include "schema_version.h"

#include <cstdlib>
#include <memory>
#include <string>

// Against a MariaDB made from migrations/01-osirose.sql (OSIROSE_TEST_DB_HOST,
// see test_sql_injection_db.cpp); skipped otherwise.

namespace {
std::string env(const char* name, const char* fallback) {
  const char* value = std::getenv(name);
  return value ? value : fallback;
}

class SchemaVersionDb : public ::testing::Test {
 protected:
  void SetUp() override {
    if (!std::getenv("OSIROSE_TEST_DB_HOST")) GTEST_SKIP() << "OSIROSE_TEST_DB_HOST not set";
    db = Core::mysqlFactory(env("OSIROSE_TEST_DB_USER", "osirose"), env("OSIROSE_TEST_DB_PASS", "osirose"),
                            env("OSIROSE_TEST_DB_NAME", "osirose"), env("OSIROSE_TEST_DB_HOST", ""),
                            static_cast<unsigned short>(std::stoi(env("OSIROSE_TEST_DB_PORT", "3306"))));
  }
  std::unique_ptr<sqlpp::mysql::connection> db;
};
}  // namespace

TEST_F(SchemaVersionDb, AFreshSchemaIsCurrent) {
  EXPECT_EQ(Core::required_schema_version, Core::schema_version(*db));
  EXPECT_TRUE(Core::schema_is_current(*db));
}

TEST_F(SchemaVersionDb, ADatabaseBehindIsNot) {
  (*db)("DELETE FROM schema_version WHERE version = " + std::to_string(Core::required_schema_version));
  EXPECT_EQ(Core::required_schema_version - 1, Core::schema_version(*db));
  EXPECT_FALSE(Core::schema_is_current(*db));
  (*db)("INSERT INTO schema_version VALUES (" + std::to_string(Core::required_schema_version) + ")");
}

TEST_F(SchemaVersionDb, ADatabaseFromBeforeTheUpdatesIsVersionZero) {
  (*db)("RENAME TABLE schema_version TO schema_version_hidden");
  const auto version = Core::schema_version(*db);
  (*db)("RENAME TABLE schema_version_hidden TO schema_version");
  EXPECT_EQ(0u, version);
}
