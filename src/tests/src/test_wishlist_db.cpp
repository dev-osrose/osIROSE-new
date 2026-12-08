#include "gtest/gtest.h"

#include "account_auth.h"
#include "connection.h"
#include "items/wishlist_db.h"
#include "mysqlconnection.h"

#include <cstdlib>

// The wishlist in the database, beside the bag's rows. Against MariaDB when
// OSIROSE_TEST_DB_HOST is set; skipped otherwise.

namespace {
std::string env(const char* name, const char* fallback) {
  const char* value = std::getenv(name);
  return value ? value : fallback;
}

constexpr char name[] = "wishlist_test";

class WishlistDbTest : public ::testing::Test {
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
  void clean() { (*db)(sqlpp::delete_from(accounts).where(accounts.username == name)); }
  std::vector<std::pair<size_t, std::string>> rows_of() {
    std::vector<std::pair<size_t, std::string>> found;
    for (const auto& row : (*db)(sqlpp::select(inventory.slot, inventory.storageType)
                                     .from(inventory)
                                     .where(inventory.charId == character)
                                     .order_by(inventory.slot.asc()))) {
      found.emplace_back(row.slot, std::string(row.storageType.value_or("")));
    }
    return found;
  }

  std::unique_ptr<sqlpp::mysql::connection> db;
  Core::AccountTable accounts{};
  Core::CharacterTable characters{};
  Core::InventoryTable inventory{};
  uint32_t character = 0;
};
}  // namespace

TEST_F(WishlistDbTest, SavingReplacesTheWishesAndLeavesTheBag) {
  (*db)(sqlpp::insert_into(inventory).set(inventory.charId = character, inventory.slot = 12, inventory.itemtype = 8,
                                          inventory.itemid = 1));
  Items::save_wishlist(*db, character, {{0, 10, 5, Component::Item{.count = 20}}});
  Items::save_wishlist(*db, character, {{3, 8, 1, Component::Item{.refine = 2, .count = 1}}});
  const auto rows = rows_of();
  ASSERT_EQ(2u, rows.size());
  EXPECT_EQ((std::pair<size_t, std::string>{3, "wishlist"}), rows[0]);
  EXPECT_EQ((std::pair<size_t, std::string>{12, "inventory"}), rows[1]);
}
