#include "gtest/gtest.h"

#include "kit/gm_kit.h"

// One table gives every GM command the access level it needs
// (accounts.access: players 1, GMs 200, admins 300).

using GmKit::say;

TEST(GmAccess, EveryCommandIsInTheTable) {
  for (const auto* name : {"/help", "/pos", "/item", "/zuly", "/tp", "/broadcast", "/whisper", "/die", "/mon",
                           "/killall", "/heal", "/invincible", "/regen"}) {
    EXPECT_TRUE(Gm::find(name)) << name;
  }
  EXPECT_EQ(100, Gm::find("/help")->level);
  EXPECT_EQ(200, Gm::find("/mon")->level);
  EXPECT_EQ(300, Gm::find("/regen")->level);
}

TEST(GmAccess, APlayersSlashLinesAreDroppedUnanswered) {
  auto es = TestKit::entity_system();
  const auto me = GmKit::character(*es, 1, GmKit::player);
  EXPECT_FALSE(Gm::Levels{}.uses_commands(GmKit::player));
  EXPECT_FALSE(Gm::execute(*es, me, "/item 1 1"));
  EXPECT_EQ("", say(*es, me, "/help"));
}

TEST(GmAccess, ACommandAboveTheLevelReadsAsUnknown) {
  auto es = TestKit::entity_system();
  const auto me = GmKit::character(*es, 1, GmKit::gm);
  const auto refused = say(*es, me, "/regen off");
  EXPECT_EQ("Unknown command /regen, or no permission for it; /help lists yours", refused);
  EXPECT_EQ("Unknown command /nothing, or no permission for it; /help lists yours", say(*es, me, "/nothing"));
}

TEST(GmAccess, HelpListsOnlyWhatTheLevelMayUse) {
  auto es = TestKit::entity_system();
  const auto me = GmKit::character(*es, 1, 100);
  const auto help = say(*es, me, "/help");
  EXPECT_NE(std::string::npos, help.find("/pos"));
  EXPECT_EQ(std::string::npos, help.find("/item"));
  EXPECT_EQ(0u, say(*es, me, "/help /pos").rfind("Help for /pos: ", 0));
  EXPECT_EQ(say(*es, me, "/help /pos"), say(*es, me, "/halp pos"));
}

TEST(GmAccess, TeleportIsAnAliasOfTp) {
  auto es = TestKit::entity_system();
  const auto me = GmKit::character(*es, 1, GmKit::gm);
  EXPECT_EQ(GmKit::wrong("Missing arguments: got 0, needs at least 3", "/tp"), say(*es, me, "/teleport"));
}

// The map server's config changes a command's level by its name
// (mapServer.gmCommandLevels); the table's levels are the defaults.
TEST(GmAccess, TheConfigChangesACommandsLevel) {
  auto es = TestKit::entity_system();
  const auto me = GmKit::character(*es, 1, 100);
  EXPECT_EQ("Unknown command /item, or no permission for it; /help lists yours", say(*es, me, "/item 5 3"));
  Gm::Levels levels;
  EXPECT_TRUE(levels.set({{"/item", 100}, {"/help", 300}}).empty());
  es->registry().ctx<Gm::Levels>() = levels;
  EXPECT_EQ("No item 5 of type 3", say(*es, me, "/item 5 3"));
  EXPECT_EQ("Unknown command /help, or no permission for it; /help lists yours", say(*es, me, "/help"));
  EXPECT_EQ(100, levels.of("/item"));
  EXPECT_EQ(200, Gm::find("/item")->level);
}

TEST(GmAccess, AnUnknownNameInTheConfigIsReported) {
  Gm::Levels levels;
  EXPECT_EQ(std::vector<std::string>{"/nothing"}, levels.set({{"/nothing", 5}, {"/pos", 200}}));
  EXPECT_EQ(200, levels.of("/pos"));
}

TEST(GmAccess, NoLevelLeftMeansAPlayerMayUseOne) {
  auto es = TestKit::entity_system();
  const auto me = GmKit::character(*es, 1, GmKit::player);
  Gm::Levels levels;
  levels.set({{"/pos", 1}});
  es->registry().ctx<Gm::Levels>() = levels;
  EXPECT_EQ("Map 1 at (520000, 520000), (5200 m, 5200 m)", say(*es, me, "/pos"));
  EXPECT_EQ("Unknown command /item, or no permission for it; /help lists yours", say(*es, me, "/item 1 1"));
}
