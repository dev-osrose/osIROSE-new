#include "gtest/gtest.h"

#include "account_auth.h"
#include "connection.h"
#include "items/bank_db.h"
#include "mysqlconnection.h"

#include <cstdlib>

// The bank in the database: claimed by one character at a time, written
// only by its holder. Against MariaDB when OSIROSE_TEST_DB_HOST is set;
// skipped otherwise.

namespace {
std::string env(const char* name, const char* fallback) {
  const char* value = std::getenv(name);
  return value ? value : fallback;
}

constexpr uint32_t first = 990001, second = 990002;  // character ids
constexpr uint32_t session = 990001;

class BankDbTest : public ::testing::Test {
 protected:
  void SetUp() override {
    if (!std::getenv("OSIROSE_TEST_DB_HOST")) GTEST_SKIP() << "OSIROSE_TEST_DB_HOST not set";
    db = Core::mysqlFactory(env("OSIROSE_TEST_DB_USER", "osirose"), env("OSIROSE_TEST_DB_PASS", "osirose"),
                            env("OSIROSE_TEST_DB_NAME", "osirose"), env("OSIROSE_TEST_DB_HOST", ""),
                            static_cast<unsigned short>(std::stoi(env("OSIROSE_TEST_DB_PORT", "3306"))));
    clean();
    ASSERT_TRUE(Core::create_account(*db, "bank_test", "pw"));
    account = (*db)(sqlpp::select(accounts.id).from(accounts).where(accounts.username == "bank_test")).front().id;
  }
  void TearDown() override {
    if (db) clean();
  }
  void clean() {
    (*db)(sqlpp::delete_from(sessions).where(sessions.id == session));
    (*db)(sqlpp::delete_from(accounts).where(accounts.username == "bank_test"));  // the bank goes with it
  }
  // `character` is on a map: its session names it.
  void playing(uint32_t character) {
    (*db)(sqlpp::delete_from(sessions).where(sessions.id == session));
    (*db)(sqlpp::insert_into(sessions).set(sessions.id = session, sessions.userid = account,
                                           sessions.charid = static_cast<int32_t>(character)));
  }

  std::unique_ptr<sqlpp::mysql::connection> db;
  Core::AccountTable accounts{};
  Core::SessionTable sessions{};
  uint32_t account = 0;
};

Items::StoredItem stored(uint16_t slot, uint8_t type, uint16_t id, uint32_t count) {
  Component::Item item{};
  item.count = count;
  item.life = 750;
  item.durability = 33;
  item.refine = 2;
  item.gemOpt = 105;
  item.hasSocket = true;
  item.isAppraised = true;
  return {slot, type, id, item};
}
}  // namespace

TEST_F(BankDbTest, ANewAccountGetsAnEmptyBank) {
  const auto bank = Items::claim_bank(*db, account, first);
  ASSERT_TRUE(bank);
  EXPECT_EQ(0, bank->money);
  EXPECT_FALSE(bank->password);
  EXPECT_TRUE(bank->items.empty());
}

TEST_F(BankDbTest, OneCharacterHoldsItAtATime) {
  playing(first);
  ASSERT_TRUE(Items::claim_bank(*db, account, first));
  EXPECT_TRUE(Items::claim_bank(*db, account, first));  // its holder, again (another map)
  EXPECT_FALSE(Items::claim_bank(*db, account, second));
  // The holder is on no map any more (logged out, or its map stopped).
  playing(second);
  EXPECT_TRUE(Items::claim_bank(*db, account, second));
  EXPECT_FALSE(Items::write_bank(*db, account, first, {}));  // no longer the holder: nothing written
}

TEST_F(BankDbTest, WrittenAndReadBack) {
  playing(first);
  ASSERT_TRUE(Items::claim_bank(*db, account, first));
  Items::BankRows rows{123456789012, "$argon2id$v=19$m=8192,t=2,p=1$c2FsdHNhbHQ$aGFzaGhhc2hoYXNoaGFzaA",
                       {stored(0, 10, 2, 40), stored(125, 8, 1, 1)}};
  ASSERT_TRUE(Items::write_bank(*db, account, first, rows));
  rows.items.pop_back();  // taken out again
  rows.password.reset();
  ASSERT_TRUE(Items::write_bank(*db, account, first, rows));

  const auto read = Items::claim_bank(*db, account, first);
  ASSERT_TRUE(read);
  EXPECT_EQ(123456789012, read->money);
  EXPECT_FALSE(read->password);
  ASSERT_EQ(1u, read->items.size());
  const auto& item = read->items[0];
  EXPECT_EQ(0, item.slot);
  EXPECT_EQ(10, item.type);
  EXPECT_EQ(2, item.id);
  EXPECT_EQ(40u, item.item.count);
  EXPECT_EQ(750, item.item.life);
  EXPECT_EQ(33, item.item.durability);
  EXPECT_EQ(2, item.item.refine);
  EXPECT_EQ(105, item.item.gemOpt);
  EXPECT_TRUE(item.item.hasSocket);
  EXPECT_TRUE(item.item.isAppraised);
}
