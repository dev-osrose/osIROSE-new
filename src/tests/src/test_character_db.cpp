#include "gtest/gtest.h"

#include "account_auth.h"
#include "character_db.h"
#include "connection.h"
#include "mysqlconnection.h"
#include "password_check.h"

#include <chrono>
#include <cstdlib>
#include <memory>
#include <string>
#include <tuple>
#include <vector>

// The account and character writes that took client strings into SQL text
// (CALL create_account / create_char / delete_character), now typed
// statements. Against MariaDB when OSIROSE_TEST_DB_HOST is set (see
// test_sql_injection_db.cpp); skipped otherwise.

namespace {
using namespace std::chrono_literals;

std::string env(const char* name, const char* fallback) {
  const char* value = std::getenv(name);
  return value ? value : fallback;
}

// Names a quoting bug would break or turn into SQL.
const std::string tricky_account = "chr_t'\\\"%_;--";
const std::string tricky_name = "O'Br\\en\";--";
const std::string plain_name = "chr_test_plain";

class CharacterDbTest : public ::testing::Test {
 protected:
  void SetUp() override {
    if (!std::getenv("OSIROSE_TEST_DB_HOST")) GTEST_SKIP() << "OSIROSE_TEST_DB_HOST not set";
    db = Core::mysqlFactory(env("OSIROSE_TEST_DB_USER", "osirose"), env("OSIROSE_TEST_DB_PASS", "osirose"),
                            env("OSIROSE_TEST_DB_NAME", "osirose"), env("OSIROSE_TEST_DB_HOST", ""),
                            static_cast<unsigned short>(std::stoi(env("OSIROSE_TEST_DB_PORT", "3306"))));
    clean();
    ASSERT_TRUE(Core::create_account(*db, tricky_account, "secret 'pw'"));
    account = id_of(tricky_account);
  }

  void TearDown() override {
    if (db) clean();
  }

  void clean() {
    (*db)(sqlpp::delete_from(characters).where(characters.name == tricky_name or characters.name == plain_name or
                                               characters.name == "chr_CaseName"));
    (*db)(sqlpp::delete_from(accounts).where(accounts.username == tricky_account or accounts.username == "chr_other"));
  }

  uint32_t id_of(const std::string& username) {
    return (*db)(sqlpp::select(accounts.id).from(accounts).where(accounts.username == username)).front().id;
  }

  uint32_t character_id(const std::string& name) {
    return (*db)(sqlpp::select(characters.id).from(characters).where(characters.name == name)).front().id;
  }

  bool delete_pending(const std::string& name) {
    return (*db)(sqlpp::select(characters.deleteDate).from(characters).where(characters.name == name))
        .front()
        .deleteDate.has_value();
  }

  const Core::AccountTable accounts{};
  const Core::CharacterTable characters{};
  const Core::InventoryTable inventory{};
  const Core::SkillTable skills{};
  uint32_t account = 0;
  std::unique_ptr<sqlpp::mysql::connection> db;
};
}  // namespace

TEST_F(CharacterDbTest, AnAccountIsStoredAsTypedAndItsPasswordChecks) {
  EXPECT_EQ(1u, (*db)(sqlpp::select(accounts.id).from(accounts).where(accounts.username == tricky_account)).size());
  const auto matches = [&](const std::string& password) {
    return !(*db)(sqlpp::select(accounts.id)
                      .from(accounts)
                      .where(accounts.id == account and Core::password_matches(accounts.password, accounts.salt, password)))
                .empty();
  };
  EXPECT_TRUE(matches("secret 'pw'"));
  EXPECT_FALSE(matches("secret"));
}

TEST_F(CharacterDbTest, ATakenAccountNameIsRefused) {
  EXPECT_FALSE(Core::create_account(*db, tricky_account, "another"));
}

TEST_F(CharacterDbTest, ACharacterNameIsStoredAsTyped) {
  ASSERT_TRUE(CharacterDb::create(*db, account, tricky_name, 0, 1, 2, 3));
  const auto rows = (*db)(sqlpp::select(characters.userid, characters.race, characters.face, characters.hair,
                                        characters.stone)
                              .from(characters)
                              .where(characters.name == tricky_name));
  ASSERT_EQ(1u, rows.size());
  const auto& row = rows.front();
  EXPECT_EQ(account, row.userid);
  EXPECT_EQ(0, row.race);
  EXPECT_EQ(1, row.face);
  EXPECT_EQ(2, row.hair);
  EXPECT_EQ(3, row.stone);
}

// The original's create_char: three items (the hat by race) and 15 skills.
TEST_F(CharacterDbTest, ANewCharacterGetsTheStartingGearAndSkills) {
  ASSERT_TRUE(CharacterDb::create(*db, account, plain_name, 1, 0, 0, 0));
  const auto id = character_id(plain_name);
  std::vector<std::tuple<uint64_t, uint64_t, uint64_t>> items;  // type, id, slot
  for (const auto& row : (*db)(sqlpp::select(inventory.itemtype, inventory.itemid, inventory.slot)
                                   .from(inventory)
                                   .where(inventory.charId == id)
                                   .order_by(inventory.slot.asc()))) {
    items.emplace_back(row.itemtype, row.itemid, row.slot);
  }
  const std::vector<std::tuple<uint64_t, uint64_t, uint64_t>> expected{{3, 30, 3}, {8, 1, 7}, {2, 221, 12}};
  EXPECT_EQ(expected, items);
  EXPECT_EQ(15u, (*db)(sqlpp::select(skills.id).from(skills).where(skills.charId == id)).size());
}

// The race's row of init_avatar.json, when the server has it; else the
// table's defaults.
TEST_F(CharacterDbTest, ANewCharacterStartsWithItsRacesStats) {
  ASSERT_TRUE(CharacterDb::create(*db, account, plain_name, 1, 0, 0, 0, CharacterDb::StartingStats{15, 14, 13, 12, 11, 9}));
  const auto rows = (*db)(sqlpp::select(characters.str, characters.dex, characters.int_, characters.con,
                                        characters.charm, characters.sense)
                              .from(characters)
                              .where(characters.name == plain_name));
  ASSERT_EQ(1u, rows.size());
  const auto& row = rows.front();
  EXPECT_EQ(15u, row.str);
  EXPECT_EQ(14u, row.dex);
  EXPECT_EQ(13u, row.int_);
  EXPECT_EQ(12u, row.con);
  EXPECT_EQ(11u, row.charm);
  EXPECT_EQ(9u, row.sense);
}

// The Start Point picked on the create screen and the race's starting
// zuly, as the original's Proc_cli_CREATE_CHAR.
TEST_F(CharacterDbTest, ANewCharacterStartsAtItsSpotWithItsZuly) {
  CharacterDb::StartingStats stats{15, 15, 15, 15, 10, 10};
  stats.zuly = 200;
  ASSERT_TRUE(CharacterDb::create(*db, account, plain_name, 0, 0, 0, 0, stats, CharacterDb::Spot{568700, 520222}));
  const auto rows = (*db)(sqlpp::select(characters.map, characters.x, characters.y, characters.zuly)
                              .from(characters)
                              .where(characters.name == plain_name));
  ASSERT_EQ(1u, rows.size());
  EXPECT_EQ(20, rows.front().map);
  EXPECT_EQ(568700, rows.front().x);
  EXPECT_EQ(520222, rows.front().y);
  EXPECT_EQ(200u, rows.front().zuly);
}

// Full stamina, as the original's tagGrowAbility::Init (MAX_STAMINA 5000).
TEST_F(CharacterDbTest, ANewCharacterStartsWithFullStamina) {
  ASSERT_TRUE(CharacterDb::create(*db, account, plain_name, 0, 0, 0, 0));
  const auto rows = (*db)(sqlpp::select(characters.stamina).from(characters).where(characters.name == plain_name));
  ASSERT_EQ(1u, rows.size());
  EXPECT_EQ(5000u, rows.front().stamina);
}

// Until its first saved revive point, on Adventure Plains.
TEST_F(CharacterDbTest, ANewCharacterRevivesOnAdventurePlains) {
  ASSERT_TRUE(CharacterDb::create(*db, account, plain_name, 0, 0, 0, 0));
  const auto rows = (*db)(sqlpp::select(characters.reviveMap, characters.reviveX, characters.reviveY)
                              .from(characters)
                              .where(characters.name == plain_name));
  ASSERT_EQ(1u, rows.size());
  EXPECT_EQ(22, rows.front().reviveMap);
  ASSERT_TRUE(rows.front().reviveX.has_value());
  ASSERT_TRUE(rows.front().reviveY.has_value());
  EXPECT_FLOAT_EQ(575208, *rows.front().reviveX);
  EXPECT_FLOAT_EQ(510801, *rows.front().reviveY);
}

TEST_F(CharacterDbTest, ATakenCharacterNameIsRefused) {
  ASSERT_TRUE(CharacterDb::create(*db, account, plain_name, 0, 0, 0, 0));
  EXPECT_FALSE(CharacterDb::create(*db, account, plain_name, 0, 0, 0, 0));
}

TEST_F(CharacterDbTest, ADeleteIsScheduledAndCancelled) {
  ASSERT_TRUE(CharacterDb::create(*db, account, tricky_name, 0, 0, 0, 0));
  CharacterDb::set_delete_time(*db, account, tricky_name, 24h);
  EXPECT_TRUE(delete_pending(tricky_name));
  CharacterDb::set_delete_time(*db, account, tricky_name, std::nullopt);
  EXPECT_FALSE(delete_pending(tricky_name));
}

// delete_character matched the account id against the character id.
TEST_F(CharacterDbTest, OnlyTheOwnersCharacterIsDeleted) {
  ASSERT_TRUE(Core::create_account(*db, "chr_other", "x"));
  ASSERT_TRUE(CharacterDb::create(*db, account, plain_name, 0, 0, 0, 0));
  CharacterDb::set_delete_time(*db, id_of("chr_other"), plain_name, 0s);
  EXPECT_FALSE(delete_pending(plain_name));
  CharacterDb::set_delete_time(*db, account, plain_name, 0s);
  EXPECT_TRUE(delete_pending(plain_name));
}

// MariaDB compares names without case (utf8_general_ci): "Raven" takes "raven".
TEST_F(CharacterDbTest, NamesAreUniqueWhateverTheCase) {
  ASSERT_TRUE(CharacterDb::create(*db, account, "chr_CaseName", 0, 1, 0, 0));
  EXPECT_FALSE(CharacterDb::create(*db, account, "CHR_casename", 0, 1, 0, 0));
}
