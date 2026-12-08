#include "gtest/gtest.h"

#include "account_auth.h"
#include "character_db.h"
#include "connection.h"
#include "memos.h"
#include "mysqlconnection.h"

#include <cstdlib>

// Memos in the database as the original kept them: left by name, refused
// for a name no character has, an empty memo or a full inbox; sent oldest
// first and deleted once sent. Against MariaDB when OSIROSE_TEST_DB_HOST is
// set; skipped otherwise.

using Reply = Memos::Reply;
using Srv = RoseCommon::Packet::SrvMemo;

namespace {
std::string env(const char* name, const char* fallback) {
  const char* value = std::getenv(name);
  return value ? value : fallback;
}

const std::string account_name = "memo_db_test";
const std::string ann = "MemoDbAnn", bob = "MemoDbBob";

class MemoDbTest : public ::testing::Test {
 protected:
  void SetUp() override {
    if (!std::getenv("OSIROSE_TEST_DB_HOST")) GTEST_SKIP() << "OSIROSE_TEST_DB_HOST not set";
    db = Core::mysqlFactory(env("OSIROSE_TEST_DB_USER", "osirose"), env("OSIROSE_TEST_DB_PASS", "osirose"),
                            env("OSIROSE_TEST_DB_NAME", "osirose"), env("OSIROSE_TEST_DB_HOST", ""),
                            static_cast<unsigned short>(std::stoi(env("OSIROSE_TEST_DB_PORT", "3306"))));
    clean();
    ASSERT_TRUE(Core::create_account(*db, account_name, "pw"));
    const auto account =
        (*db)(sqlpp::select(accounts.id).from(accounts).where(accounts.username == account_name)).front().id;
    for (const auto* name : {&ann, &bob}) ASSERT_TRUE(CharacterDb::create(*db, account, *name, 0, 1, 1, 1));
  }
  void TearDown() override {
    if (db) clean();
  }
  void clean() {
    (*db)(sqlpp::delete_from(characters).where(characters.name == ann or characters.name == bob));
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

TEST_F(MemoDbTest, AMemoIsSentOnceOldestFirstThenDeleted) {
  EXPECT_EQ(Srv::SEND_OK, Memos::send(*db, ann, "memodbbob", "first", 100));  // any case
  EXPECT_EQ(Srv::SEND_OK, Memos::send(*db, ann, bob, "second", 200));
  EXPECT_EQ(2, Memos::count(*db, id(bob)));
  EXPECT_EQ(0, Memos::count(*db, id(ann)));

  const auto page = Memos::take(*db, id(bob));
  ASSERT_EQ(2u, page.size());
  EXPECT_EQ(100u, page[0].get_date());
  EXPECT_EQ(ann, page[0].get_source());
  EXPECT_EQ("first", page[0].get_message());
  EXPECT_EQ("second", page[1].get_message());
  EXPECT_EQ(0, Memos::count(*db, id(bob)));
  EXPECT_TRUE(Memos::take(*db, id(bob)).empty());
}

TEST_F(MemoDbTest, APageIsAtMostFive) {
  for (int i = 0; i < 7; ++i) Memos::send(*db, ann, bob, "m" + std::to_string(i), i);
  EXPECT_EQ(5u, Memos::take(*db, id(bob)).size());
  EXPECT_EQ(2, Memos::count(*db, id(bob)));
}

TEST_F(MemoDbTest, BadMemosAndAFullInboxAreRefused) {
  EXPECT_EQ(Srv::INVALID_TARGET, Memos::send(*db, ann, "", "hi", 0));
  EXPECT_EQ(Srv::INVALID_CONTENT, Memos::send(*db, ann, bob, "", 0));
  EXPECT_EQ(Srv::NOT_EXIST, Memos::send(*db, ann, "MemoDbNobody", "hi", 0));
  for (int i = 0; i < Memos::max_kept; ++i) Memos::send(*db, ann, bob, "m", i);
  EXPECT_EQ(Srv::INBOX_FULL, Memos::send(*db, ann, bob, "one more", 0));
  EXPECT_EQ(Memos::max_kept, Memos::count(*db, id(bob)));
}

TEST_F(MemoDbTest, ALongMemoIsCut) {
  Memos::send(*db, ann, bob, std::string(900, 'x'), 0);
  EXPECT_EQ(Memos::max_text, Memos::take(*db, id(bob)).at(0).get_message().size());
}
