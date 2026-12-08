#include "gtest/gtest.h"

#include "account_auth.h"
#include "connection.h"
#include "mysqlconnection.h"
#include "quests/quest_log.h"

#include <cstdlib>

// The quests in the database. Against MariaDB when OSIROSE_TEST_DB_HOST is
// set; skipped otherwise.

namespace {
std::string env(const char* name, const char* fallback) {
  const char* value = std::getenv(name);
  return value ? value : fallback;
}

constexpr char name[] = "quest_log_test";

class QuestLogDbTest : public ::testing::Test {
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
  // The character and its quests go with the account.
  void clean() { (*db)(sqlpp::delete_from(accounts).where(accounts.username == name)); }

  std::unique_ptr<sqlpp::mysql::connection> db;
  Core::AccountTable accounts{};
  Core::CharacterTable characters{};
  uint32_t character = 0;
};
}  // namespace

TEST_F(QuestLogDbTest, ANewCharacterHasNoQuests) {
  const auto q = QuestLog::load(*db, character);
  EXPECT_EQ(0, QuestLog::free_slot(q));
  EXPECT_EQ(Component::Quests{}.switches, q.switches);
}

TEST_F(QuestLogDbTest, WhatIsSavedComesBackAndASecondSaveReplacesIt) {
  Component::Quests q{};
  q.quests[4].id = 1001;
  q.quests[4].vars[2] = -3;
  QuestLog::set_switch(q, 77, true);
  QuestLog::save(*db, character, q);
  auto back = QuestLog::load(*db, character);
  EXPECT_EQ(4, QuestLog::slot_of(back, 1001));
  EXPECT_EQ(-3, back.quests[4].vars[2]);
  EXPECT_TRUE(QuestLog::switch_on(back, 77));

  q.quests[4] = {};
  QuestLog::save(*db, character, q);
  back = QuestLog::load(*db, character);
  EXPECT_FALSE(QuestLog::slot_of(back, 1001).has_value());
  EXPECT_TRUE(QuestLog::switch_on(back, 77));
}
