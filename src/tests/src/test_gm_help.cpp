#include "gtest/gtest.h"

#include "kit/gm_kit.h"

#include <sstream>

// /help: the commands a level may use, by group, and one command explained
// (its arguments, level and examples). Every answer goes out a whisper per
// line, each short enough for the client's chat, none starting with '/'
// (the client hides those).

using GmKit::say;
using GmKit::wrong;

namespace {
std::vector<std::string> split(const std::string& text) {
  std::vector<std::string> lines;
  std::istringstream in(text);
  for (std::string line; std::getline(in, line);) lines.push_back(line);
  return lines;
}

bool has_line(const std::string& text, const std::string& line) {
  const auto lines = split(text);
  return std::find(lines.begin(), lines.end(), line) != lines.end();
}
}  // namespace

TEST(GmHelp, ExplainsACommandsArgumentsLevelAndExamples) {
  auto es = TestKit::entity_system();
  const auto me = GmKit::character(*es, 1, GmKit::gm);
  const auto help = say(*es, me, "/help set");
  const auto lines = split(help);
  ASSERT_LE(6u, lines.size()) << help;
  EXPECT_EQ("Help for /set: sets one ability, yours or a player's", lines[0]);
  EXPECT_EQ("Usage: /set <ability> <value> [name]", lines[1]);
  EXPECT_EQ(0u, lines[2].rfind("<ability>: str dex int con cha sen", 0)) << lines[2];
  EXPECT_TRUE(has_line(help, "Level: 200 on yourself, 300 on another player")) << help;
  EXPECT_TRUE(has_line(help, "Example: /set str 50")) << help;
  EXPECT_EQ(help, say(*es, me, "/help /set"));
}

TEST(GmHelp, ShowsTheAliases) {
  auto es = TestKit::entity_system();
  const auto me = GmKit::character(*es, 1, GmKit::gm);
  EXPECT_TRUE(has_line(say(*es, me, "/help tp"), "Alias: /teleport"));
  EXPECT_TRUE(has_line(say(*es, me, "/help teleport"), "Alias: /teleport"));
  EXPECT_TRUE(has_line(say(*es, me, "/halp help"), "Alias: /halp"));
}

TEST(GmHelp, TheLevelLineFollowsTheConfig) {
  auto es = TestKit::entity_system();
  const auto me = GmKit::character(*es, 1, GmKit::admin);
  Gm::Levels levels;
  levels.set({{"/mon", 250}});
  es->registry().ctx<Gm::Levels>() = levels;
  EXPECT_TRUE(has_line(say(*es, me, "/help mon"), "Level: 250"));
}

TEST(GmHelp, ListsTheLevelsCommandsByGroupWithWhatEachDoes) {
  auto es = TestKit::entity_system();
  const auto gm = GmKit::character(*es, 1, GmKit::gm);
  const auto list = say(*es, gm, "/help");
  const auto lines = split(list);
  ASSERT_FALSE(lines.empty());
  EXPECT_EQ("Your commands by group; /help <command> explains one", lines[0]);
  EXPECT_TRUE(has_line(list, "Info:")) << list;
  EXPECT_TRUE(has_line(list, "- /pos: where you are: your map, and x and y in units and in metres")) << list;
  EXPECT_TRUE(has_line(list, "Monsters and maps:")) << list;
  EXPECT_EQ(std::string::npos, list.find("/regen"));  // an admin's
  EXPECT_EQ(std::string::npos, list.find(" other"));
  const auto support = GmKit::character(*es, 2, 100);
  EXPECT_FALSE(has_line(say(*es, support, "/help"), "Monsters and maps:"));
}

TEST(GmHelp, RefusesWhatIsNotTheLevels) {
  auto es = TestKit::entity_system();
  const auto me = GmKit::character(*es, 1, GmKit::gm);
  EXPECT_EQ("No command /regen for you; /help lists yours", say(*es, me, "/help regen"));
  EXPECT_EQ("No command /nothing for you; /help lists yours", say(*es, me, "/help nothing"));
  EXPECT_EQ(wrong("Too many arguments: got 2, takes at most 1", "/help"), say(*es, me, "/help set exp"));
}

// Every command explained: lines that fit the chat, never one the client
// hides, with a usage and an example.
TEST(GmHelp, EveryCommandHasHelpThatFits) {
  auto es = TestKit::entity_system();
  const auto me = GmKit::character(*es, 1, GmKit::admin);
  for (const auto& command : Gm::commands()) {
    if (!command.run) continue;
    EXPECT_FALSE(command.group.empty()) << command.name;
    EXPECT_FALSE(command.summary.empty()) << command.name;
    EXPECT_EQ(0u, command.usage.rfind(command.name, 0)) << command.name;
    const auto help = say(*es, me, "/help " + std::string(command.name));
    EXPECT_NE(std::string::npos, help.find("\nExample: " + std::string(command.name))) << help;
    for (const auto& line : split(help)) {
      EXPECT_FALSE(line.empty()) << command.name;
      EXPECT_NE('/', line.front()) << line;
      EXPECT_GE(Gm::max_line, line.size()) << line;
    }
  }
  for (const auto& line : split(say(*es, me, "/help"))) {
    EXPECT_NE('/', line.front()) << line;
    EXPECT_GE(Gm::max_line, line.size()) << line;
  }
}

TEST(GmHelp, LongLinesBreakAtSpacesAndNewLinesSplit) {
  EXPECT_EQ((std::vector<std::string>{"one", "two"}), Gm::lines("one\n\ntwo"));
  std::string words = "word";
  for (int i = 0; i < 59; ++i) words += " word";
  const auto lines = Gm::lines(words);
  ASSERT_EQ(2u, lines.size());
  EXPECT_GE(Gm::max_line, lines[0].size());
  EXPECT_EQ(words, lines[0] + " " + lines[1]);
  EXPECT_EQ(2u, Gm::lines(std::string(Gm::max_line + 1, 'x')).size());
}

// A wrong use says what is wrong, then the command's usage.
TEST(GmHelp, AWrongUseSaysWhatIsWrong) {
  auto es = TestKit::entity_system();
  const auto me = GmKit::character(*es, 1, GmKit::gm);
  EXPECT_EQ(wrong("Missing arguments: got 0, needs at least 2", "/set"), say(*es, me, "/set"));
  EXPECT_EQ(wrong("Unknown ability '5'; abilities: str dex int con cha sen job statpoints skillpoints hp mp "
                  "stamina union",
                  "/set"),
            say(*es, me, "/set 5 5"));
  EXPECT_EQ(wrong("'lots' is not a valid value: a whole number", "/set"), say(*es, me, "/set str lots"));
  EXPECT_EQ(wrong("Too many arguments: got 1, takes none", "/pos"), say(*es, me, "/pos here"));
  EXPECT_EQ(wrong("'many' is not a valid count: a whole number; at most 50 spawn", "/mon"), say(*es, me, "/mon 1 many"));
}

TEST(GmHelp, EveryCommandAnswersAWrongUseWithItsUsage) {
  auto es = TestKit::entity_system();
  const auto me = GmKit::character(*es, 1, GmKit::admin);
  for (const auto* line :
       {"/help a b", "/pos x", "/die now", "/item", "/item a 1", "/item 1 1 1 1 1 1 1", "/zuly", "/zuly lots", "/tp 1 2",
        "/tp x 1 1", "/kick", "/mute Player2", "/mute Player2 0", "/unmute", "/goto", "/summon a b", "/broadcast",
        "/whisper Player2", "/mon", "/mon x", "/killall", "/killall 0", "/heal a b", "/invincible maybe", "/regen",
        "/regen maybe", "/set", "/set str", "/exp", "/exp 0", "/level", "/level 211", "/skill", "/skill lots",
        "/skill forget", "/skill reset a b"}) {
    const auto answer = split(say(*es, me, line));
    std::string name = line;
    name = name.substr(0, name.find(' '));
    ASSERT_EQ(2u, answer.size()) << line;
    EXPECT_EQ("Usage: " + std::string(Gm::find(name)->usage), answer[1]) << line;
  }
}
