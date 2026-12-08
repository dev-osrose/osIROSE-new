#include "gtest/gtest.h"

#include "connection.h"
#include "mysqlconnection.h"
#include "quests/objects.h"

#include <cstdlib>

// The townspeople's quest variables in the database, kept across restarts.
// Against MariaDB when OSIROSE_TEST_DB_HOST is set; skipped otherwise.

namespace {
std::string env(const char* name, const char* fallback) {
  const char* value = std::getenv(name);
  return value ? value : fallback;
}

constexpr uint16_t first = 65001;  // NPC ids no data has
constexpr uint16_t second = 65002;

class NpcVarsDbTest : public ::testing::Test {
 protected:
  void SetUp() override {
    if (!std::getenv("OSIROSE_TEST_DB_HOST")) GTEST_SKIP() << "OSIROSE_TEST_DB_HOST not set";
    db = Core::mysqlFactory(env("OSIROSE_TEST_DB_USER", "osirose"), env("OSIROSE_TEST_DB_PASS", "osirose"),
                            env("OSIROSE_TEST_DB_NAME", "osirose"), env("OSIROSE_TEST_DB_HOST", ""),
                            static_cast<unsigned short>(std::stoi(env("OSIROSE_TEST_DB_PORT", "3306"))));
    clean();
  }
  void TearDown() override {
    if (db) clean();
  }
  void clean() { (*db)(sqlpp::delete_from(table).where(table.npcId == first || table.npcId == second)); }

  std::unique_ptr<sqlpp::mysql::connection> db;
  Core::NpcVariableTable table{};
};
}  // namespace

TEST_F(NpcVarsDbTest, OnlyTheChangedAreSavedAndTheyComeBack) {
  QuestObjects::NpcVars vars;
  vars.by_npc[first][0] = 3;
  vars.by_npc[first][19] = -7;
  vars.by_npc[second][1] = 5;
  vars.changed = {first};
  QuestObjects::save(*db, vars);
  EXPECT_TRUE(vars.changed.empty());

  const auto back = QuestObjects::load(*db);
  ASSERT_TRUE(back.by_npc.contains(first));
  EXPECT_EQ(3, back.by_npc.at(first)[0]);
  EXPECT_EQ(-7, back.by_npc.at(first)[19]);
  EXPECT_FALSE(back.by_npc.contains(second));  // never changed: not saved
  EXPECT_TRUE(back.changed.empty());
}

TEST_F(NpcVarsDbTest, ASecondSaveReplacesTheFirst) {
  QuestObjects::NpcVars vars;
  vars.by_npc[first][2] = 1;
  vars.changed = {first};
  QuestObjects::save(*db, vars);
  vars.by_npc[first][2] = 0;
  vars.by_npc[first][4] = 9;
  vars.changed = {first};
  QuestObjects::save(*db, vars);
  const auto back = QuestObjects::load(*db).by_npc.at(first);
  EXPECT_EQ(0, back[2]);
  EXPECT_EQ(9, back[4]);
}
