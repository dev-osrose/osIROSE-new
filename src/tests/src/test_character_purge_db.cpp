#include "gtest/gtest.h"

#include "account_auth.h"
#include "character_db.h"
#include "clans.h"
#include "connection.h"
#include "mysqlconnection.h"

#include <chrono>
#include <cstdlib>
#include <memory>
#include <string>

// Characters whose delete time has passed go for good, with every row tied
// to them, when their account next lists its characters (the original's
// Proc_cli_CHAR_LIST); never a clan's master. Against MariaDB when
// OSIROSE_TEST_DB_HOST is set; skipped otherwise.

namespace {
using namespace std::chrono_literals;

std::string env(const char* name, const char* fallback) {
  const char* value = std::getenv(name);
  return value ? value : fallback;
}

constexpr char mine[] = "prg_account", theirs[] = "prg_other";
constexpr char doomed[] = "prg_doomed", friend_[] = "prg_friend", clan_name[] = "prg_clan";
constexpr uint32_t session_id = 987654;

class CharacterPurgeDbTest : public ::testing::Test {
 protected:
  void SetUp() override {
    if (!std::getenv("OSIROSE_TEST_DB_HOST")) GTEST_SKIP() << "OSIROSE_TEST_DB_HOST not set";
    db = Core::mysqlFactory(env("OSIROSE_TEST_DB_USER", "osirose"), env("OSIROSE_TEST_DB_PASS", "osirose"),
                            env("OSIROSE_TEST_DB_NAME", "osirose"), env("OSIROSE_TEST_DB_HOST", ""),
                            static_cast<unsigned short>(std::stoi(env("OSIROSE_TEST_DB_PORT", "3306"))));
    clean();
    ASSERT_TRUE(Core::create_account(*db, mine, "pw"));
    ASSERT_TRUE(Core::create_account(*db, theirs, "pw"));
    account = account_id(mine);
    other = account_id(theirs);
  }
  void TearDown() override {
    if (db) clean();
  }
  void clean() {
    (*db)(sqlpp::delete_from(sessions).where(sessions.id == session_id));
    (*db)(sqlpp::delete_from(accounts).where(accounts.username == mine or accounts.username == theirs));
    (*db)(sqlpp::delete_from(clans).where(clans.name == clan_name));
  }

  uint32_t account_id(const std::string& name) {
    return (*db)(sqlpp::select(accounts.id).from(accounts).where(accounts.username == name)).front().id;
  }
  // A character of `owner`, made as the client makes one (gear, skills).
  uint32_t make(uint32_t owner, const std::string& name) {
    EXPECT_TRUE(CharacterDb::create(*db, owner, name, 0, 1, 1, 1));
    return (*db)(sqlpp::select(characters.id).from(characters).where(characters.name == name)).front().id;
  }
  // Its delete time `ago` in the past (negative: still to come).
  void due(const std::string& name, std::chrono::seconds ago) {
    const auto when = std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now() - ago);
    (*db)(sqlpp::update(characters).set(characters.deleteDate = when).where(characters.name == name));
  }
  bool exists(uint32_t id) {
    return !(*db)(sqlpp::select(characters.id).from(characters).where(characters.id == id)).empty();
  }
  uint32_t clan_with(uint32_t id, uint8_t rank) {
    const auto clan = (*db)(sqlpp::insert_into(clans).set(clans.name = clan_name)).last_insert_id;
    (*db)(sqlpp::update(characters)
              .set(characters.clanid = clan, characters.clanRank = rank)
              .where(characters.id == id));
    return static_cast<uint32_t>(clan);
  }
  // Rows of `table` whose `column` is `id`.
  template <class Table, class Column>
  size_t rows(const Table& table, const Column& column, uint32_t id) {
    return (*db)(sqlpp::select(column).from(table).where(column == id)).size();
  }

  const Core::AccountTable accounts{};
  const Core::CharacterTable characters{};
  const Core::InventoryTable inventory{};
  const Core::SkillTable skills{};
  const Core::HotbarTable hotbar{};
  const Core::QuestDataTable quests{};
  const Core::FriendsTable friends{};
  const Core::MemoTable memos{};
  const Core::BankTable banks{};
  const Core::SessionTable sessions{};
  const Core::PartyTable parties{};
  const Core::PartyMembersTable party_members{};
  const Core::ClanTable clans{};
  uint32_t account = 0, other = 0;
  std::unique_ptr<sqlpp::mysql::connection> db;
};
}  // namespace

TEST_F(CharacterPurgeDbTest, APastDueCharacterGoesWithEverythingTiedToIt) {
  const auto id = make(account, doomed);
  const auto pal = make(other, friend_);
  (*db)(sqlpp::insert_into(inventory).set(inventory.charId = id, inventory.slot = 3, inventory.itemtype = 8,
                                          inventory.itemid = 1, inventory.storageType = "wishlist"));
  (*db)(sqlpp::insert_into(hotbar).set(hotbar.charId = id, hotbar.slot = 0, hotbar.type = 1, hotbar.slotId = 1));
  (*db)(sqlpp::insert_into(quests).set(quests.charId = id, quests.data = "{}"));
  (*db)(sqlpp::insert_into(friends).set(friends.charId = id, friends.friendId = pal));
  (*db)(sqlpp::insert_into(friends).set(friends.charId = pal, friends.friendId = id));
  (*db)(sqlpp::insert_into(memos).set(memos.charId = id, memos.date = 1, memos.sender = friend_, memos.message = "hi"));
  (*db)(sqlpp::insert_into(memos).set(memos.charId = pal, memos.date = 1, memos.sender = doomed, memos.message = "yo"));
  (*db)(sqlpp::insert_into(banks).set(banks.accountId = account, banks.holder = id));
  (*db)(sqlpp::insert_into(sessions).set(sessions.id = session_id, sessions.userid = account, sessions.charid = id));
  const auto party = (*db)(sqlpp::insert_into(parties).set(parties.leaderId = id)).last_insert_id;
  (*db)(sqlpp::insert_into(party_members).set(party_members.id = party, party_members.memberId = pal));
  due(doomed, 1s);

  EXPECT_EQ(std::vector<uint32_t>{id}, CharacterDb::purge_due(*db, account));

  EXPECT_FALSE(exists(id));
  EXPECT_EQ(0u, rows(inventory, inventory.charId, id));
  EXPECT_EQ(0u, rows(skills, skills.charId, id));
  EXPECT_EQ(0u, rows(hotbar, hotbar.charId, id));
  EXPECT_EQ(0u, rows(quests, quests.charId, id));
  EXPECT_EQ(0u, rows(friends, friends.charId, id));
  EXPECT_EQ(0u, rows(friends, friends.friendId, id));  // its friend's row of it too
  EXPECT_EQ(0u, rows(memos, memos.charId, id));
  EXPECT_EQ(1u, rows(memos, memos.charId, pal));  // what it wrote stays its reader's
  EXPECT_EQ(0u, rows(parties, parties.id, static_cast<uint32_t>(party)));
  EXPECT_EQ(0u, rows(party_members, party_members.id, static_cast<uint32_t>(party)));
  EXPECT_FALSE((*db)(sqlpp::select(banks.holder).from(banks).where(banks.accountId == account)).front().holder);
  EXPECT_FALSE((*db)(sqlpp::select(sessions.charid).from(sessions).where(sessions.id == session_id)).front().charid);
  // The other's character and its own rows stay.
  EXPECT_TRUE(exists(pal));
  EXPECT_LT(0u, rows(inventory, inventory.charId, pal));
}

TEST_F(CharacterPurgeDbTest, OneNotYetDueStays) {
  const auto id = make(account, doomed);
  due(doomed, -1h);
  EXPECT_TRUE(CharacterDb::purge_due(*db, account).empty());
  EXPECT_TRUE(exists(id));
  EXPECT_LT(0u, rows(skills, skills.charId, id));
}

TEST_F(CharacterPurgeDbTest, OneNeverDeletedStays) {
  const auto id = make(account, doomed);
  EXPECT_TRUE(CharacterDb::purge_due(*db, account).empty());
  EXPECT_TRUE(exists(id));
}

TEST_F(CharacterPurgeDbTest, AClansMasterIsNotDeletedButAMemberIs) {
  const auto master = make(account, doomed);
  const auto member = make(account, friend_);
  const auto clan = clan_with(master, Clans::Rank::master);
  (*db)(sqlpp::update(characters)
            .set(characters.clanid = clan, characters.clanRank = Clans::Rank::junior)
            .where(characters.id == member));
  // Its delete is refused (the original's WSV_DELETE_CHAR of 0xffffffff)...
  EXPECT_FALSE(CharacterDb::set_delete_time(*db, account, doomed, 0s));
  EXPECT_FALSE((*db)(sqlpp::select(characters.deleteDate).from(characters).where(characters.id == master))
                   .front()
                   .deleteDate);
  // ... and one asked before it became master waits until it hands over.
  due(doomed, 1s);
  EXPECT_TRUE(CharacterDb::set_delete_time(*db, account, friend_, 0s));
  EXPECT_EQ(std::vector<uint32_t>{member}, CharacterDb::purge_due(*db, account));
  EXPECT_TRUE(exists(master));
  EXPECT_FALSE(exists(member));
}

TEST_F(CharacterPurgeDbTest, AnotherAccountsCharactersAreLeftAlone) {
  const auto theirs_id = make(other, friend_);
  due(friend_, 1s);
  EXPECT_TRUE(CharacterDb::purge_due(*db, account).empty());
  EXPECT_TRUE(exists(theirs_id));
}
