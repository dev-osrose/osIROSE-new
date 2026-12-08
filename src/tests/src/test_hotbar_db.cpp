#include "gtest/gtest.h"

#include "account_auth.h"
#include "connection.h"
#include "hotbar.h"
#include "mysqlconnection.h"

#include <cstdlib>

// The hotbar in the database. Against MariaDB when OSIROSE_TEST_DB_HOST is
// set; skipped otherwise.

namespace {
std::string env(const char* name, const char* fallback) {
  const char* value = std::getenv(name);
  return value ? value : fallback;
}

constexpr char name[] = "hotbar_test";

class HotbarDbTest : public ::testing::Test {
 protected:
  void SetUp() override {
    if (!std::getenv("OSIROSE_TEST_DB_HOST")) GTEST_SKIP() << "OSIROSE_TEST_DB_HOST not set";
    db = Core::mysqlFactory(env("OSIROSE_TEST_DB_USER", "osirose"), env("OSIROSE_TEST_DB_PASS", "osirose"),
                            env("OSIROSE_TEST_DB_NAME", "osirose"), env("OSIROSE_TEST_DB_HOST", ""),
                            static_cast<unsigned short>(std::stoi(env("OSIROSE_TEST_DB_PORT", "3306"))));
    clean();
    ASSERT_TRUE(Core::create_account(*db, name, "pw"));
    const auto account = (*db)(sqlpp::select(accounts.id).from(accounts).where(accounts.username == name)).front().id;
    (*db)(sqlpp::insert_into(characters).set(characters.name = name, characters.userid = account));
    character = (*db)(sqlpp::select(characters.id).from(characters).where(characters.name == name)).front().id;
  }
  void TearDown() override {
    if (db) clean();
  }
  // The character and its hotbar go with the account.
  void clean() { (*db)(sqlpp::delete_from(accounts).where(accounts.username == name)); }

  std::unique_ptr<sqlpp::mysql::connection> db;
  Core::AccountTable accounts{};
  Core::CharacterTable characters{};
  uint32_t character = 0;
};

Hotbars::Icons icons(std::initializer_list<std::tuple<size_t, uint8_t, uint16_t>> set) {
  Hotbars::Icons bar{};
  for (const auto& [slot, type, id] : set) {
    bar[slot].set_type(type);
    bar[slot].set_slotId(id);
  }
  return bar;
}

bool same(const Hotbars::Icons& a, const Hotbars::Icons& b) {
  for (size_t slot = 0; slot < a.size(); ++slot) {
    if (a[slot].get_type() != b[slot].get_type() || a[slot].get_slotId() != b[slot].get_slotId()) return false;
  }
  return true;
}
}  // namespace

TEST_F(HotbarDbTest, ANewCharactersHotbarIsEmpty) {
  EXPECT_TRUE(same(Hotbars::Icons{}, Hotbars::load(*db, character)));
}

TEST_F(HotbarDbTest, WhatIsSavedComesBackAndAnEmptiedSlotGoes) {
  Hotbars::save(*db, character, icons({{0, 1, 12}, {5, 3, 2}, {31, 4, 7}}));
  EXPECT_TRUE(same(icons({{0, 1, 12}, {5, 3, 2}, {31, 4, 7}}), Hotbars::load(*db, character)));
  Hotbars::save(*db, character, icons({{5, 3, 4}}));
  EXPECT_TRUE(same(icons({{5, 3, 4}}), Hotbars::load(*db, character)));
}
