#include "gtest/gtest.h"

#include "components/position.h"
#include "components/quests.h"
#include "entity_system.h"
#include "kit/test_kit.h"
#include "outbox.h"
#include "quests/quest_log.h"
#include "quests/requests.h"
#include "srv_quest_data_reply.h"

using RoseCommon::Packet::CliQuestDataReq;
using RoseCommon::Packet::SrvQuestDataReply;

namespace {
constexpr uint16_t quest_id = 1001;
constexpr uint16_t npc_id = 1001;
constexpr float x0 = 520000;

const char* scripts = R"([{"Patterns": [[
  {"Name": "talk", "CheckNext": false, "Conditions": [{"Type": 13, "Npc": 1001}],
   "Rewards": [{"Type": 0, "Quest": 1001, "Op": 1}]},
  {"Name": "warp", "CheckNext": false, "Conditions": [],
   "Rewards": [{"Type": 7, "Zone": 1, "X": 530000, "Y": 520000, "PartyOption": 0}]},
  {"Name": "later", "CheckNext": false, "Conditions": [],
   "Rewards": [{"Type": 13, "Who": 0, "Seconds": 5, "Trigger": "timed"}]},
  {"Name": "timed", "CheckNext": false, "Conditions": [], "Rewards": [{"Type": 0, "Quest": 1001, "Op": 1}]},
  {"Name": "join", "CheckNext": false, "Conditions": [], "Rewards": [{"Type": 0, "Quest": 1001, "Op": 1}]}
]]}])";

class QuestRequestsTest : public ::testing::Test {
 protected:
  void SetUp() override {
    auto data = std::const_pointer_cast<GameData>(TestKit::game_data());
    data->quests = QuestData::Db::from_json(nlohmann::json::parse(scripts));
    data->quests.add_server_only("join");  // a map's join trigger
    es = TestKit::entity_system(data);
    me = TestKit::character(*es, 4000, x0, x0);
  }
  Registry& registry() { return es->registry(); }
  Component::Quests& quests() { return registry().get<Component::Quests>(me); }
  void ask(CliQuestDataReq::QuestDataRequestType type, uint8_t slot, int32_t id) {
    registry().ctx<Outbox>().messages.clear();
    QuestRequests::request(*es, me, CliQuestDataReq::create(type, slot, id));
  }
  void trigger(const char* name) { ask(CliQuestDataReq::TRIGGER, 0, static_cast<int32_t>(QuestData::hash(name))); }
  std::vector<const SrvQuestDataReply*> replies() {
    std::vector<const SrvQuestDataReply*> found;
    for (const auto& m : registry().ctx<Outbox>().messages) {
      if (const auto* p = dynamic_cast<const SrvQuestDataReply*>(m.packet.get()); p && m.entity == me) {
        found.push_back(p);
      }
    }
    return found;
  }

  std::unique_ptr<EntitySystem> es;
  Entity me = entt::null;
};
}  // namespace

TEST_F(QuestRequestsTest, AQuestIsDroppedFromItsSlotWhenTheIdMatches) {
  quests().quests[3].id = quest_id;
  ask(CliQuestDataReq::REMOVE, 3, 999);
  ASSERT_EQ(1u, replies().size());
  EXPECT_EQ(SrvQuestDataReply::REMOVE_FAIL, replies()[0]->get_result());
  EXPECT_EQ(quest_id, quests().quests[3].id);
  ask(CliQuestDataReq::REMOVE, 3, quest_id);
  ASSERT_EQ(1u, replies().size());
  EXPECT_EQ(SrvQuestDataReply::REMOVE_SUCCESS, replies()[0]->get_result());
  EXPECT_EQ(3, replies()[0]->get_slot());
  EXPECT_FALSE(QuestLog::slot_of(quests(), quest_id).has_value());
}

TEST_F(QuestRequestsTest, AClientCannotAddAQuestItself) {
  ask(CliQuestDataReq::ADD, 0, quest_id);
  ASSERT_EQ(1u, replies().size());
  EXPECT_EQ(SrvQuestDataReply::ADD_FAIL, replies()[0]->get_result());
  EXPECT_FALSE(QuestLog::slot_of(quests(), quest_id).has_value());
}

TEST_F(QuestRequestsTest, ATriggerOfAnNpcWithin60MetersRunsAndSucceeds) {
  es->create_npc(0, npc_id, 1, (x0 + 5900) / 100, x0 / 100, 0, 0);  // in meters
  trigger("talk");
  ASSERT_EQ(1u, replies().size());
  EXPECT_EQ(SrvQuestDataReply::TRIGGER_SUCCESS, replies()[0]->get_result());
  EXPECT_EQ(static_cast<int32_t>(QuestData::hash("talk")), replies()[0]->get_id());
  EXPECT_TRUE(QuestLog::slot_of(quests(), quest_id).has_value());
}

TEST_F(QuestRequestsTest, AnNpcFurtherOffIsNotReachedAndNothingIsSaid) {
  es->create_npc(0, npc_id, 1, (x0 + 6100) / 100, x0 / 100, 0, 0);
  trigger("talk");
  EXPECT_TRUE(replies().empty());
  EXPECT_FALSE(QuestLog::slot_of(quests(), quest_id).has_value());
}

TEST_F(QuestRequestsTest, AnNpcOnAnotherMapIsNotReached) {
  es->create_npc(0, npc_id, 2, x0 / 100, x0 / 100, 0, 0);
  trigger("talk");
  EXPECT_FALSE(QuestLog::slot_of(quests(), quest_id).has_value());
}

TEST_F(QuestRequestsTest, TriggersOnlyTheServerRunsAreRefused) {
  trigger("join");
  trigger("timed");  // a delayed reward's
  EXPECT_TRUE(replies().empty());
  EXPECT_FALSE(QuestLog::slot_of(quests(), quest_id).has_value());
}

TEST_F(QuestRequestsTest, ATeleportComesAfterTheReply) {
  trigger("warp");
  ASSERT_EQ(1u, replies().size());
  EXPECT_EQ(SrvQuestDataReply::TRIGGER_SUCCESS, replies()[0]->get_result());
  EXPECT_EQ(530000.f, registry().get<Component::Position>(me).x);
}
