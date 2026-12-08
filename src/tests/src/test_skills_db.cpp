#include "gtest/gtest.h"

#include "account_auth.h"
#include "connection.h"
#include "mysqlconnection.h"
#include "skills/skills_db.h"

#include <algorithm>
#include <cstdlib>

// Skills in the database, with their slots. Against MariaDB when
// OSIROSE_TEST_DB_HOST is set; skipped otherwise.

namespace {
std::string env(const char* name, const char* fallback) {
  const char* value = std::getenv(name);
  return value ? value : fallback;
}

constexpr char name[] = "skills_test";

class SkillsDbTest : public ::testing::Test {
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
  // The character and its skills go with the account.
  void clean() { (*db)(sqlpp::delete_from(accounts).where(accounts.username == name)); }

  std::unique_ptr<sqlpp::mysql::connection> db;
  Core::AccountTable accounts{};
  Core::CharacterTable characters{};
  uint32_t character = 0;
};

Component::Skills skills(std::initializer_list<std::tuple<uint16_t, uint16_t, uint8_t>> set) {
  Component::Skills s;
  for (const auto& [slot, id, level] : set) {
    s.skills[slot].set_id(id);
    s.skills[slot].set_level(level);
  }
  return s;
}
}  // namespace

TEST_F(SkillsDbTest, StartSkillsHaveNoSlot) {
  const Core::SkillTable table{};
  (*db)(sqlpp::insert_into(table).set(table.charId = character, table.id = 11, table.level = 1));
  const auto stored = Skillset::load(*db, character);
  ASSERT_EQ(1u, stored.size());
  EXPECT_EQ(11, stored[0].id);
  EXPECT_FALSE(stored[0].slot);
}

TEST_F(SkillsDbTest, WhatIsSavedComesBackInItsSlotAndAForgottenOneGoes) {
  Skillset::save(*db, character, skills({{0, 11, 1}, {31, 101, 2}}));
  auto stored = Skillset::load(*db, character);
  std::ranges::sort(stored, {}, &Skillset::Stored::id);
  ASSERT_EQ(2u, stored.size());
  EXPECT_EQ(11, stored[0].id);
  EXPECT_EQ(0, stored[0].slot);
  EXPECT_EQ(101, stored[1].id);
  EXPECT_EQ(2, stored[1].level);
  EXPECT_EQ(31, stored[1].slot);
  Skillset::save(*db, character, skills({{31, 101, 2}}));
  EXPECT_EQ(1u, Skillset::load(*db, character).size());
}
