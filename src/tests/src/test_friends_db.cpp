#include "gtest/gtest.h"

#include "account_auth.h"
#include "character_db.h"
#include "connection.h"
#include "friends_db.h"
#include "mysqlconnection.h"

#include <cstdlib>

// Friends lists in the database: a pair added, a friend taken off one list
// (the other keeps its row, shown as not listing back), a list loaded with
// names. Against MariaDB when OSIROSE_TEST_DB_HOST is set; skipped otherwise.

using Messenger::Effect;

namespace {
std::string env(const char* name, const char* fallback) {
  const char* value = std::getenv(name);
  return value ? value : fallback;
}

const std::string account_name = "friends_db_test";
const std::string ann = "FriendsDbAnn", bob = "FriendsDbBob", cid = "FriendsDbCid";

class FriendsDbTest : public ::testing::Test {
 protected:
  void SetUp() override {
    if (!std::getenv("OSIROSE_TEST_DB_HOST")) GTEST_SKIP() << "OSIROSE_TEST_DB_HOST not set";
    db = Core::mysqlFactory(env("OSIROSE_TEST_DB_USER", "osirose"), env("OSIROSE_TEST_DB_PASS", "osirose"),
                            env("OSIROSE_TEST_DB_NAME", "osirose"), env("OSIROSE_TEST_DB_HOST", ""),
                            static_cast<unsigned short>(std::stoi(env("OSIROSE_TEST_DB_PORT", "3306"))));
    clean();
    ASSERT_TRUE(Core::create_account(*db, account_name, "pw"));
    const auto account = (*db)(sqlpp::select(accounts.id).from(accounts).where(accounts.username == account_name))
                             .front()
                             .id;
    for (const auto* name : {&ann, &bob, &cid}) ASSERT_TRUE(CharacterDb::create(*db, account, *name, 0, 1, 1, 1));
  }
  void TearDown() override {
    if (db) clean();
  }
  void clean() {
    (*db)(sqlpp::delete_from(characters).where(characters.name == ann or characters.name == bob or
                                               characters.name == cid));
    (*db)(sqlpp::delete_from(accounts).where(accounts.username == account_name));
  }
  uint32_t id(const std::string& name) {
    return (*db)(sqlpp::select(characters.id).from(characters).where(characters.name == name)).front().id;
  }

  std::unique_ptr<sqlpp::mysql::connection> db;
  const Core::AccountTable accounts{};
  const Core::CharacterTable characters{};
};
}  // namespace

TEST_F(FriendsDbTest, APairIsListedBothWaysWithNames) {
  FriendsDb::apply(*db, {Effect::Kind::AddPair, id(ann), id(bob)});
  FriendsDb::apply(*db, {Effect::Kind::AddPair, id(ann), id(cid)});
  FriendsDb::apply(*db, {Effect::Kind::AddPair, id(ann), id(bob)});  // again: no harm
  const auto list = FriendsDb::load(*db, id(ann));
  ASSERT_EQ(2u, list.size());
  const auto& b = list[0].id == id(bob) ? list[0] : list[1];
  EXPECT_EQ(bob, b.name);
  EXPECT_TRUE(b.lists_me);
  EXPECT_EQ(1u, FriendsDb::load(*db, id(bob)).size());
}

TEST_F(FriendsDbTest, OneTakenOffIsStillListedByTheOther) {
  FriendsDb::apply(*db, {Effect::Kind::AddPair, id(ann), id(bob)});
  FriendsDb::apply(*db, {Effect::Kind::Remove, id(ann), id(bob)});
  EXPECT_TRUE(FriendsDb::load(*db, id(ann)).empty());
  const auto theirs = FriendsDb::load(*db, id(bob));
  ASSERT_EQ(1u, theirs.size());
  EXPECT_FALSE(theirs[0].lists_me);
}

TEST_F(FriendsDbTest, ADeletedCharacterLeavesTheLists) {
  FriendsDb::apply(*db, {Effect::Kind::AddPair, id(ann), id(bob)});
  (*db)(sqlpp::delete_from(characters).where(characters.name == bob));
  EXPECT_TRUE(FriendsDb::load(*db, id(ann)).empty());
}
