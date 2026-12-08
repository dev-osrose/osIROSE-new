#include "gtest/gtest.h"

#include "cmapclient.h"
#include "components/basic_info.h"
#include "components/event_object.h"
#include "components/npc.h"
#include "components/position.h"
#include "entity_system.h"
#include "kit/test_kit.h"
#include "outbox.h"
#include "quests/objects.h"
#include "quests/requests.h"
#include "srv_event_status.h"
#include "srv_npc_show.h"
#include "srv_quest_data_reply.h"

// What quests keep on the townspeople and the event objects (CObjNPC,
// CObjEVENT): twenty variables each, the first their status, shown to those
// around; event objects placed from the map's data and selected by
// condition 012; townspeople hidden and shown again (reward 034).

using QuestEngine::Outcome;
using RoseCommon::Packet::SrvEventStatus;

namespace {
constexpr uint16_t guard = 1001;
constexpr uint16_t smith = 1002;
constexpr float x0 = 520000;

const char* scripts = R"([{"Patterns": [[
  {"Name": "set", "CheckNext": false, "Conditions": [{"Type": 13, "Npc": 1001}],
   "Rewards": [{"Type": 11, "Who": 0, "Variable": 0, "Value": 3, "Op": 5}]},
  {"Name": "check", "CheckNext": false,
   "Conditions": [{"Type": 13, "Npc": 1001}, {"Type": 11, "Who": 0, "Variable": 0, "Value": 3, "Op": 0}], "Rewards": []},
  {"Name": "compare", "CheckNext": false,
   "Conditions": [{"Type": 17, "Npc1": {"Npc": 1001, "Variable": 1}, "Npc2": {"Npc": 1002, "Variable": 1}, "Op": 1}],
   "Rewards": []},
  {"Name": "event", "CheckNext": false, "Conditions": [{"Type": 12, "Zone": 1, "X": 33, "Y": 31, "Event": 2}],
   "Rewards": [{"Type": 11, "Who": 1, "Variable": 0, "Value": 1, "Op": 5}]},
  {"Name": "near-event", "CheckNext": false,
   "Conditions": [{"Type": 12, "Zone": 1, "X": 33, "Y": 31, "Event": 2}, {"Type": 21, "ObjectType": 1, "Radius": 10}],
   "Rewards": []},
  {"Name": "hide", "CheckNext": false, "Conditions": [{"Type": 13, "Npc": 1001}], "Rewards": [{"Type": 34, "Hide": 0}]},
  {"Name": "toggle", "CheckNext": false, "Conditions": [{"Type": 13, "Npc": 1001}], "Rewards": [{"Type": 34, "Hide": 2}]}
]]}])";

class QuestObjectsTest : public ::testing::Test {
 protected:
  void SetUp() override {
    auto data = std::const_pointer_cast<GameData>(TestKit::game_data());
    data->quests = QuestData::Db::from_json(nlohmann::json::parse(scripts));
    data->event_objects[1] = {{2, 33, 31, x0 + 500, x0}, {3, 33, 31, x0 + 900000, x0}};
    data->event_objects[2] = {{2, 33, 31, x0, x0}};  // another map's
    es = TestKit::entity_system(data);
    me = TestKit::character(*es, 4000, x0, x0);
    npc = es->create_npc(0, guard, 1, x0 / 100, x0 / 100, 0, 0);
    es->create_npc(0, smith, 1, x0 / 100, x0 / 100, 0, 0);
  }
  Registry& registry() { return es->registry(); }
  Outcome run(const char* name, std::optional<float> reach = std::nullopt) {
    registry().ctx<Outbox>().messages.clear();
    return QuestRequests::trigger(*es, me, QuestData::hash(name), reach);
  }
  Entity event(uint16_t id) {
    for (const auto [entity, object] : registry().view<Component::EventObject>().each()) {
      if (object.event_id == id) return entity;
    }
    return entt::null;
  }
  uint16_t id_of(Entity e) { return registry().get<Component::BasicInfo>(e).id; }
  template <class Packet>
  std::vector<const Packet*> around(Entity of) {
    std::vector<const Packet*> found;
    for (const auto& m : registry().ctx<Outbox>().messages) {
      const auto* p = dynamic_cast<const Packet*>(m.packet.get());
      if (p && m.entity == of && m.to == Outbox::To::Nearby) found.push_back(p);
    }
    return found;
  }

  std::unique_ptr<EntitySystem> es;
  Entity me = entt::null;
  Entity npc = entt::null;
};
}  // namespace

TEST_F(QuestObjectsTest, AnNpcsVariableARewardSetsIsCheckedAndItsStatusShown) {
  EXPECT_NE(Outcome::Success, run("check"));
  EXPECT_EQ(Outcome::Success, run("set"));
  EXPECT_EQ(3, QuestObjects::npc_var(registry(), guard, 0));
  EXPECT_EQ(3, registry().get<Component::Npc>(npc).event_status);
  const auto shown = around<SrvEventStatus>(npc);
  ASSERT_EQ(1u, shown.size());
  EXPECT_EQ(id_of(npc), shown[0]->get_object_id());
  EXPECT_EQ(3, shown[0]->get_status());
  EXPECT_EQ(Outcome::Success, run("check"));
  // Set again to what it is: nothing to show.
  run("set");
  EXPECT_TRUE(around<SrvEventStatus>(npc).empty());
}

TEST_F(QuestObjectsTest, TwoNpcsVariablesCompared) {
  EXPECT_NE(Outcome::Success, run("compare"));
  QuestObjects::set_npc_var(*es, guard, 1, 5);
  EXPECT_EQ(Outcome::Success, run("compare"));
  EXPECT_EQ(0, QuestObjects::npc_var(registry(), guard, QuestObjects::var_count));  // past the twenty
}

TEST_F(QuestObjectsTest, TheMapsEventObjectsArePlacedWithTheirIds) {
  ASSERT_TRUE(registry().valid(event(2)));
  ASSERT_TRUE(registry().valid(event(3)));
  EXPECT_EQ(2, std::ranges::distance(registry().view<Component::EventObject>()));
  const auto add = QuestObjects::appearance(registry(), event(2));
  EXPECT_EQ(id_of(event(2)), add.get_id());
  EXPECT_EQ(33, add.get_x());
  EXPECT_EQ(31, add.get_y());
  EXPECT_EQ(2, add.get_event_id());
  EXPECT_EQ(0, add.get_status());
}

TEST_F(QuestObjectsTest, AnEventObjectIsSelectedItsVariableSetAndItsStatusShown) {
  EXPECT_EQ(Outcome::Success, run("event", QuestRequests::npc_reach));
  EXPECT_EQ(1, registry().get<Component::EventObject>(event(2)).vars[0]);
  const auto shown = around<SrvEventStatus>(event(2));
  ASSERT_EQ(1u, shown.size());
  EXPECT_EQ(1, shown[0]->get_status());
  EXPECT_EQ(1, QuestObjects::appearance(registry(), event(2)).get_status());
}

TEST_F(QuestObjectsTest, AnEventObjectOutOfReachIsNotSelectedAndTheTriggerFails) {
  registry().get<Component::Position>(me).x = x0 + 7000;
  EXPECT_EQ(Outcome::Failed, run("event", QuestRequests::npc_reach));
  EXPECT_EQ(0, registry().get<Component::EventObject>(event(2)).vars[0]);
}

TEST_F(QuestObjectsTest, Condition021MeasuresFromTheSelectedEventObject) {
  EXPECT_EQ(Outcome::Success, run("near-event"));  // 5 m off
  registry().get<Component::Position>(me).x = x0 + 1600;
  EXPECT_NE(Outcome::Success, run("near-event"));  // 11 m off
}

TEST_F(QuestObjectsTest, AnNpcIsHiddenAndShownAgain) {
  EXPECT_EQ(Outcome::Success, run("hide"));
  auto shown = around<RoseCommon::Packet::SrvNpcShow>(npc);
  ASSERT_EQ(1u, shown.size());
  EXPECT_EQ(id_of(npc), shown[0]->get_id());
  EXPECT_EQ(0, shown[0]->get_show());
  // A newcomer sees it with a negative id: its client keeps it hidden.
  EXPECT_EQ(static_cast<int16_t>(-guard), static_cast<int16_t>(CMapClient::create_srv_npc_char(*es, npc).get_npcId()));

  EXPECT_EQ(Outcome::Success, run("toggle"));
  shown = around<RoseCommon::Packet::SrvNpcShow>(npc);
  ASSERT_EQ(1u, shown.size());
  EXPECT_EQ(1, shown[0]->get_show());
  EXPECT_EQ(guard, CMapClient::create_srv_npc_char(*es, npc).get_npcId());
}

TEST_F(QuestObjectsTest, SavedVariablesComeBackWithTheirStatusShownAndNothingToSave) {
  QuestObjects::NpcVars saved;
  saved.by_npc[guard][0] = 4;
  saved.by_npc[guard][5] = 2;
  QuestObjects::restore(registry(), std::move(saved));
  EXPECT_EQ(2, QuestObjects::npc_var(registry(), guard, 5));
  EXPECT_EQ(4, registry().get<Component::Npc>(npc).event_status);
  EXPECT_TRUE(registry().ctx<QuestObjects::NpcVars>().changed.empty());
  // One placed later has its status too.
  const auto later = es->create_npc(0, guard, 1, x0 / 100, x0 / 100, 0, 0);
  EXPECT_EQ(4, registry().get<Component::Npc>(later).event_status);
}
