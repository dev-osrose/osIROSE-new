#include "gtest/gtest.h"

#include "account_auth.h"
#include "character_db.h"
#include "clans_db.h"
#include "connection.h"
#include "mysqlconnection.h"

#include <cstdlib>

// Clans in the database: founding (a name taken once, any case), joining,
// ranks, texts, leaving and disbanding. Against MariaDB when
// OSIROSE_TEST_DB_HOST is set; skipped otherwise.

using Clans::Effect;
namespace Rank = Clans::Rank;

namespace {
std::string env(const char* name, const char* fallback) {
  const char* value = std::getenv(name);
  return value ? value : fallback;
}

const std::string account_name = "clans_db_test";
const std::string ann = "ClansDbAnn", bob = "ClansDbBob";
const std::string clan_name = "ClansDbWolves";

class ClansDbTest : public ::testing::Test {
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
    (*db)(sqlpp::delete_from(clans).where(clans.name == clan_name));
    (*db)(sqlpp::delete_from(characters).where(characters.name == ann or characters.name == bob));
    (*db)(sqlpp::delete_from(accounts).where(accounts.username == account_name));
  }
  uint32_t id(const std::string& name) {
    return (*db)(sqlpp::select(characters.id).from(characters).where(characters.name == name)).front().id;
  }
  Effect found(const std::string& name) {
    return {.kind = Effect::Kind::Found, .who = id(ann), .name = name, .slogan = "Howl", .mark_back = 3, .mark_center = 4};
  }

  std::unique_ptr<sqlpp::mysql::connection> db;
  const Core::AccountTable accounts{};
  const Core::CharacterTable characters{};
  const Core::ClanTable clans{};
};
}  // namespace

TEST_F(ClansDbTest, AClanIsFoundedOnceWithItsMaster) {
  EXPECT_FALSE(ClansDb::load(*db, id(ann)));
  const auto clan = ClansDb::found(*db, found(clan_name));
  ASSERT_TRUE(clan);
  EXPECT_EQ(clan_name, clan->name);
  EXPECT_EQ("Howl", clan->slogan);
  EXPECT_EQ(1, clan->level);
  EXPECT_EQ(3, clan->mark_back);
  EXPECT_EQ(4, clan->mark_center);
  ASSERT_EQ(1u, clan->members.size());
  EXPECT_EQ(ann, clan->members[0].name);
  EXPECT_EQ(Rank::master, clan->members[0].rank);
  EXPECT_FALSE(ClansDb::found(*db, found("clansdbwolves")));  // any case
}

TEST_F(ClansDbTest, MembersJoinRiseAndLeave) {
  const auto clan = ClansDb::found(*db, found(clan_name));
  ASSERT_TRUE(clan);
  ClansDb::apply(*db, {.kind = Effect::Kind::Join, .who = id(bob), .clan = clan->id, .rank = Rank::junior});
  ClansDb::apply(*db, {.kind = Effect::Kind::SetRank, .who = id(bob), .clan = clan->id, .rank = Rank::senior});
  ClansDb::apply(*db, {.kind = Effect::Kind::Texts, .clan = clan->id, .notice = "Hunt at dawn"});
  auto loaded = ClansDb::load(*db, id(bob));
  ASSERT_TRUE(loaded);
  EXPECT_EQ("Hunt at dawn", loaded->notice);
  EXPECT_EQ("Howl", loaded->slogan);  // not changed
  ASSERT_EQ(2u, loaded->members.size());
  const auto& b = loaded->members[0].id == id(bob) ? loaded->members[0] : loaded->members[1];
  EXPECT_EQ(Rank::senior, b.rank);

  ClansDb::apply(*db, {.kind = Effect::Kind::Leave, .who = id(bob), .clan = clan->id});
  EXPECT_FALSE(ClansDb::load(*db, id(bob)));
  EXPECT_EQ(1u, ClansDb::load(*db, id(ann))->members.size());

  ClansDb::apply(*db, {.kind = Effect::Kind::Disband, .clan = clan->id});
  EXPECT_FALSE(ClansDb::load(*db, id(ann)));
  EXPECT_TRUE((*db)(sqlpp::select(clans.id).from(clans).where(clans.name == clan_name)).empty());
}

TEST_F(ClansDbTest, AMarkIsKeptOncePerCooldown) {
  const auto clan = ClansDb::found(*db, found(clan_name));
  ASSERT_TRUE(clan);
  EXPECT_FALSE(ClansDb::mark_of(*db, clan->id));  // never uploaded
  const Effect mark{.kind = Effect::Kind::Mark, .who = id(ann), .clan = clan->id, .mark_center = 0xBEEF,
                    .data = {1, 2, 3}};
  const auto now = int64_t{1'000'000'000};
  EXPECT_EQ(Clans::Marking::Set, ClansDb::set_mark(*db, mark, now));
  EXPECT_EQ((std::vector<uint8_t>{1, 2, 3}), ClansDb::mark_of(*db, clan->id));
  const auto loaded = ClansDb::load(*db, id(ann));
  EXPECT_EQ(0, loaded->mark_back);
  EXPECT_EQ(0xBEEF, loaded->mark_center);
  EXPECT_EQ(now, loaded->mark_at);

  auto again = mark;
  again.data = {4};
  const auto cooldown = Clans::mark_cooldown.count();
  EXPECT_EQ(Clans::Marking::TooSoon, ClansDb::set_mark(*db, again, now + cooldown - 1));
  EXPECT_EQ((std::vector<uint8_t>{1, 2, 3}), ClansDb::mark_of(*db, clan->id));
  EXPECT_EQ(Clans::Marking::Set, ClansDb::set_mark(*db, again, now + cooldown));
  EXPECT_EQ((std::vector<uint8_t>{4}), ClansDb::mark_of(*db, clan->id));

  again.clan = clan->id + 1000;  // no such clan
  EXPECT_EQ(Clans::Marking::Failed, ClansDb::set_mark(*db, again, now + 3 * cooldown));
  ClansDb::apply(*db, {.kind = Effect::Kind::Disband, .clan = clan->id});
}

TEST_F(ClansDbTest, TheClansStandingAndAContributionAreSaved) {
  const auto clan = ClansDb::found(*db, found(clan_name));
  ASSERT_TRUE(clan);
  ClansDb::apply(*db, {.kind = Effect::Kind::Vars, .clan = clan->id, .level = 3, .score = 50, .money = 5'000'000'000,
                       .skills = {{3431, 0}, {12, 77}}});
  ClansDb::apply(*db, {.kind = Effect::Kind::Contribution, .who = id(ann), .clan = clan->id, .contribution = 12});
  auto loaded = ClansDb::load(*db, id(ann));
  ASSERT_TRUE(loaded);
  EXPECT_EQ(3, loaded->level);
  EXPECT_EQ(50, loaded->score);
  EXPECT_EQ(5'000'000'000, loaded->money);
  EXPECT_EQ((std::vector<Clans::Skill>{{3431, 0}, {12, 77}}), loaded->skills);  // in the order learned
  EXPECT_EQ(12, loaded->members[0].contribution);

  ClansDb::apply(*db, {.kind = Effect::Kind::Vars, .clan = clan->id, .level = 3, .score = 50, .skills = {{12, 77}}});
  EXPECT_EQ((std::vector<Clans::Skill>{{12, 77}}), ClansDb::load(*db, id(ann))->skills);
  ClansDb::apply(*db, {.kind = Effect::Kind::Disband, .clan = clan->id});  // its skills with it
  const Core::ClanSkillTable skills{};
  EXPECT_TRUE((*db)(sqlpp::select(skills.skill).from(skills).where(skills.clanId == static_cast<int32_t>(clan->id))).empty());
}
