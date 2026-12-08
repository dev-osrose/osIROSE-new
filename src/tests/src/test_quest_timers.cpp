#include "gtest/gtest.h"

#include "components/basic_info.h"
#include "components/call_in.h"
#include "components/position.h"
#include "components/quests.h"
#include "entity_system.h"
#include "kit/test_kit.h"
#include "outbox.h"
#include "quests/objects.h"
#include "quests/quest_log.h"
#include "quests/requests.h"
#include "quests/timers.h"
#include "srv_announce_chat.h"
#include "srv_normal_chat.h"
#include "srv_quest_data_reply.h"
#include "srv_shout_chat.h"

// What quests do to the world: the selected townsperson speaks (012),
// monsters come (008), a townsperson runs a trigger later with no player
// (013), every player of the map runs one at the next tick (019), the
// client runs a script of its own (029).

using QuestEngine::Outcome;
using namespace std::chrono_literals;

namespace {
constexpr uint16_t guard = 1001;
constexpr float x0 = 520000;

std::string trigger(const std::string& name, const std::string& conditions, const std::string& rewards) {
  return R"({"Name": ")" + name + R"(", "CheckNext": false, "Conditions": [)" + conditions + R"(], "Rewards": [)" +
         rewards + "]}";
}
const std::string select_guard = R"({"Type": 13, "Npc": 1001})";
const std::string add_quest = R"({"Type": 0, "Quest": 5, "Op": 1})";

std::shared_ptr<GameData> data() {
  auto d = std::const_pointer_cast<GameData>(TestKit::game_data());
  const std::vector<std::string> triggers{
      trigger("chat", select_guard, R"({"Type": 12, "MessageType": 0, "String": 1})"),
      trigger("shout", select_guard, R"({"Type": 12, "MessageType": 1, "String": 1})"),
      trigger("announce", select_guard, R"({"Type": 12, "MessageType": 2, "String": 1})"),
      trigger("mute", "", R"({"Type": 12, "MessageType": 0, "String": 1})"),
      trigger("monsters", "", R"({"Type": 8, "Monster": 50, "Count": 3, "Who": 0, "Zone": 0, "X": 0, "Y": 0, "Range": 1000, "Team": 7})"),
      trigger("there", "",
              R"({"Type": 8, "Monster": 50, "Count": 500, "Who": 3, "Zone": 1, "X": 530000, "Y": 510000, "Range": 0, "Team": 0})"),
      trigger("later", select_guard, R"({"Type": 13, "Who": 0, "Seconds": 5, "Trigger": "npc-alone"})"),
      trigger("npc-alone", select_guard, R"({"Type": 11, "Who": 0, "Variable": 2, "Value": 9, "Op": 5})"),
      trigger("later-player", select_guard, R"({"Type": 13, "Who": 0, "Seconds": 5, "Trigger": "needs-player"})"),
      trigger("needs-player", R"({"Type": 3, "Abilities": [{"Ability": 31, "Value": 1, "Op": 2}]})",
              R"({"Type": 11, "Who": 0, "Variable": 3, "Value": 1, "Op": 5})"),
      trigger("everyone", "", R"({"Type": 19, "Zone": 1, "Team": 0, "Trigger": "all"})"),
      trigger("team-7", "", R"({"Type": 19, "Zone": 1, "Team": 7, "Trigger": "all"})"),
      trigger("all", "", add_quest),
      trigger("script", "", R"({"Type": 29, "Script": "OpenStore"})"),
  };
  std::string json = R"([{"Patterns": [[)";
  for (size_t i = 0; i < triggers.size(); ++i) json += (i ? "," : "") + triggers[i];
  d->quests = QuestData::Db::from_json(nlohmann::json::parse(json + "]]}]"));
  d->quest_strings[1] = "Halt!";
  d->npc_names[guard] = "Guard";
  return d;
}

class QuestTimersTest : public ::testing::Test {
 protected:
  void SetUp() override {
    es = TestKit::entity_system(data());
    me = TestKit::character(*es, 4000, x0, x0);
    other = TestKit::character(*es, 4001, x0, x0);
    npc = es->create_npc(0, guard, 1, x0 / 100, x0 / 100, 0, 0);
  }
  Registry& registry() { return es->registry(); }
  Outcome run(const char* name) {
    registry().ctx<Outbox>().messages.clear();
    return QuestRequests::trigger(*es, me, QuestData::hash(name), std::nullopt);
  }
  template <class Packet>
  std::vector<const Packet*> sent(Entity from, Outbox::To how) {
    std::vector<const Packet*> found;
    for (const auto& m : registry().ctx<Outbox>().messages) {
      const auto* p = dynamic_cast<const Packet*>(m.packet.get());
      if (p && m.entity == from && m.to == how) found.push_back(p);
    }
    return found;
  }
  std::vector<Component::CallIn> calls() {
    std::vector<Component::CallIn> found;
    for (const auto [e, c] : registry().view<Component::CallIn>().each()) found.push_back(c);
    return found;
  }
  bool has_quest(Entity who) { return QuestLog::slot_of(registry().get<Component::Quests>(who), 5).has_value(); }

  std::unique_ptr<EntitySystem> es;
  Entity me = entt::null;
  Entity other = entt::null;
  Entity npc = entt::null;
};
}  // namespace

TEST_F(QuestTimersTest, TheSelectedNpcSpeaksToThoseAroundByShoutOrToTheMap) {
  EXPECT_EQ(Outcome::Success, run("chat"));
  const auto chat = sent<RoseCommon::Packet::SrvNormalChat>(npc, Outbox::To::Nearby);
  ASSERT_EQ(1u, chat.size());
  EXPECT_EQ(registry().get<Component::BasicInfo>(npc).id, chat[0]->get_charId());
  EXPECT_EQ("Halt!", chat[0]->get_message());

  EXPECT_EQ(Outcome::Success, run("shout"));
  const auto shout = sent<RoseCommon::Packet::SrvShoutChat>(npc, Outbox::To::Map);
  ASSERT_EQ(1u, shout.size());
  EXPECT_EQ("Guard", shout[0]->get_sender());

  EXPECT_EQ(Outcome::Success, run("announce"));
  const auto announce = sent<RoseCommon::Packet::SrvAnnounceChat>(npc, Outbox::To::Map);
  ASSERT_EQ(1u, announce.size());
  EXPECT_EQ("Halt!", announce[0]->get_message());
  EXPECT_EQ("Guard", announce[0]->get_name());

  // No NPC selected: nobody to say it.
  EXPECT_NE(Outcome::Success, run("mute"));
}

TEST_F(QuestTimersTest, MonstersComeAroundThePlayerOnTheQuestsTeam) {
  EXPECT_EQ(Outcome::Success, run("monsters"));
  const auto came = calls();
  ASSERT_EQ(3u, came.size());
  for (const auto& c : came) {
    EXPECT_EQ(50, c.npc);
    EXPECT_EQ(1, c.map);
    EXPECT_LE(std::abs(c.x - x0), 1000.f);
    EXPECT_LE(std::abs(c.y - x0), 1000.f);
    EXPECT_EQ(7, c.team);
  }
}

TEST_F(QuestTimersTest, MonstersComeAtAPlaceGivenAtMostAHundred) {
  EXPECT_EQ(Outcome::Success, run("there"));
  const auto came = calls();
  ASSERT_EQ(100u, came.size());
  EXPECT_EQ(530000.f, came[0].x);
  EXPECT_EQ(510000.f, came[0].y);
  EXPECT_EQ(0, came[0].team);
}

TEST_F(QuestTimersTest, ANpcRunsATriggerLaterWithNoPlayer) {
  const auto now = QuestTimers::Clock::now();
  EXPECT_EQ(Outcome::Success, run("later"));
  QuestTimers::run(*es, now + 4s);
  EXPECT_EQ(0, QuestObjects::npc_var(registry(), guard, 2));
  QuestTimers::run(*es, now + 6s);
  EXPECT_EQ(9, QuestObjects::npc_var(registry(), guard, 2));
  EXPECT_FALSE(registry().all_of<QuestTimers::Later>(npc));
}

TEST_F(QuestTimersTest, WhatNeedsAPlayerFailsInAnNpcsTrigger) {
  EXPECT_EQ(Outcome::Success, run("later-player"));
  QuestTimers::run(*es, QuestTimers::Clock::now() + 6s);
  EXPECT_EQ(0, QuestObjects::npc_var(registry(), guard, 3));
}

TEST_F(QuestTimersTest, EveryPlayerOfTheMapRunsAZoneTriggerAtTheNextTick) {
  EXPECT_EQ(Outcome::Success, run("everyone"));
  EXPECT_FALSE(has_quest(me));
  registry().ctx<Outbox>().messages.clear();
  QuestTimers::run(*es, QuestTimers::Clock::now());
  EXPECT_TRUE(has_quest(me));
  EXPECT_TRUE(has_quest(other));
  EXPECT_EQ(1u, sent<RoseCommon::Packet::SrvQuestDataReply>(other, Outbox::To::Entity).size());
}

TEST_F(QuestTimersTest, AZoneTriggerForATeamReachesOnlyIt) {
  registry().get<Component::BasicInfo>(other).teamId = 7;
  EXPECT_EQ(Outcome::Success, run("team-7"));
  QuestTimers::run(*es, QuestTimers::Clock::now());
  EXPECT_FALSE(has_quest(me));
  EXPECT_TRUE(has_quest(other));
}

TEST_F(QuestTimersTest, AClientScriptRewardIsTheClients) { EXPECT_EQ(Outcome::Success, run("script")); }
