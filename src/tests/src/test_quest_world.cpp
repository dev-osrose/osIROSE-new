#include "gtest/gtest.h"

#include "components/basic_info.h"
#include "components/position.h"
#include "components/quests.h"
#include "entity_system.h"
#include "kit/test_kit.h"
#include "outbox.h"
#include "pk.h"
#include "quests/quest_log.h"
#include "quests/requests.h"
#include "quests/world.h"
#include "srv_npc_event.h"
#include "srv_player_char.h"
#include "srv_quest_data_reply.h"
#include "srv_remove_object.h"

// Triggers the world runs: a monster's death trigger right after the kill,
// a map's join trigger, its kill and dead triggers when a player kills a
// player with PK on; and a team a quest changes, shown again.

using RoseCommon::Packet::CliQuestDataReq;
using RoseCommon::Packet::SrvQuestDataReply;

namespace {
constexpr uint16_t map_id = 1;
constexpr uint16_t hunted = 900;  // a monster with a death trigger
constexpr uint16_t plain = 901;   // one without

std::string adds(uint16_t quest) { return R"({"Type": 0, "Quest": )" + std::to_string(quest) + R"(, "Op": 1})"; }

std::shared_ptr<GameData> data() {
  auto d = std::const_pointer_cast<GameData>(TestKit::game_data());
  d->quests = QuestData::Db::from_json(nlohmann::json::parse(R"([{"Patterns": [[
    {"Name": "hunt", "CheckNext": true, "Conditions": [{"Type": 0, "Quest": 77}], "Rewards": []},
    {"Name": "hunt-2", "CheckNext": false, "Conditions": [], "Rewards": [)" + adds(1) + R"(]},
    {"Name": "join", "CheckNext": false, "Conditions": [],
     "Rewards": [)" + adds(2) + R"(, {"Type": 3, "Abilities": [{"Ability": 34, "Value": 7, "Op": 5}]}]},
    {"Name": "kill", "CheckNext": false, "Conditions": [], "Rewards": [)" + adds(3) + R"(]},
    {"Name": "dead", "CheckNext": false, "Conditions": [], "Rewards": [)" + adds(4) + R"(]},
    {"Name": "team", "CheckNext": false, "Conditions": [],
     "Rewards": [{"Type": 3, "Abilities": [{"Ability": 34, "Value": 120, "Op": 5}]}]},
    {"Name": "pvp", "CheckNext": false, "Conditions": [], "Rewards": [{"Type": 20, "NumberType": 0}]}
  ]]}])"));
  d->death_triggers[hunted] = "hunt";
  d->quests.mark_owners(d->death_triggers);
  d->zone_triggers[map_id] = {"join", "kill", "dead"};
  return d;
}

class QuestWorldTest : public ::testing::Test {
 protected:
  void SetUp() override {
    es = TestKit::entity_system(data());
    me = TestKit::character(*es, 4000);
    other = TestKit::character(*es, 4001);
  }
  Registry& registry() { return es->registry(); }
  bool has(Entity who, uint16_t quest) {
    return QuestLog::slot_of(registry().get<Component::Quests>(who), quest).has_value();
  }
  void clear() { registry().ctx<Outbox>().messages.clear(); }
  void ask(const char* name) {
    QuestRequests::request(*es, me, CliQuestDataReq::create(CliQuestDataReq::TRIGGER, 0,
                                                            static_cast<int32_t>(QuestData::hash(name))));
  }
  template <class Packet>
  std::vector<const Packet*> sent(Entity to, Outbox::To how = Outbox::To::Entity) {
    std::vector<const Packet*> found;
    for (const auto& m : registry().ctx<Outbox>().messages) {
      const auto* p = dynamic_cast<const Packet*>(m.packet.get());
      if (p && m.entity == to && m.to == how) found.push_back(p);
    }
    return found;
  }

  std::unique_ptr<EntitySystem> es;
  Entity me = entt::null;
  Entity other = entt::null;
};
}  // namespace

TEST_F(QuestWorldTest, ADeathTriggerRunsOnlyRightAfterTheKill) {
  ask("hunt");
  EXPECT_TRUE(sent<SrvQuestDataReply>(me).empty());
  EXPECT_FALSE(has(me, 1));

  QuestWorld::npc_died(*es, me, hunted);
  const auto told = sent<RoseCommon::Packet::SrvNpcEvent>(me);
  ASSERT_EQ(1u, told.size());
  EXPECT_EQ(hunted, told[0]->get_id());
  clear();
  ask("hunt");  // its first fails, the next of the pattern runs
  ASSERT_EQ(1u, sent<SrvQuestDataReply>(me).size());
  EXPECT_EQ(SrvQuestDataReply::TRIGGER_SUCCESS, sent<SrvQuestDataReply>(me)[0]->get_result());
  EXPECT_TRUE(has(me, 1));

  // Once.
  registry().get<Component::Quests>(me) = {};
  ask("hunt");
  EXPECT_FALSE(has(me, 1));
}

TEST_F(QuestWorldTest, AMonsterWithoutADeathTriggerOrAKillerThatIsNoPlayerSaysNothing) {
  QuestWorld::npc_died(*es, me, plain);
  QuestWorld::npc_died(*es, entt::null, hunted);
  EXPECT_TRUE(registry().ctx<Outbox>().messages.empty());
}

TEST_F(QuestWorldTest, TheMapsJoinTriggerRunsWithoutAReplyOrAShowing) {
  QuestWorld::joined(*es, me);
  EXPECT_TRUE(has(me, 2));
  EXPECT_EQ(7, registry().get<Component::BasicInfo>(me).teamId);
  EXPECT_TRUE(sent<SrvQuestDataReply>(me).empty());
  EXPECT_TRUE(sent<RoseCommon::Packet::SrvRemoveObject>(me, Outbox::To::NearbyExceptMe).empty());
}

TEST_F(QuestWorldTest, APlayerKillWithPkOnRunsTheKillAndDeadTriggers) {
  QuestWorld::pk_death(*es, me, other);
  EXPECT_FALSE(has(me, 3));  // PK off

  Pk::start(registry(), map_id);
  Pk::set(registry(), map_id, true);
  QuestWorld::pk_death(*es, me, other);
  EXPECT_TRUE(has(me, 3));
  EXPECT_TRUE(has(other, 4));
  EXPECT_EQ(1u, sent<SrvQuestDataReply>(me).size());
  EXPECT_EQ(1u, sent<SrvQuestDataReply>(other).size());
}

TEST_F(QuestWorldTest, ATeamAQuestChangesIsShownAgain) {
  QuestRequests::trigger(*es, me, QuestData::hash("team"), std::nullopt);
  EXPECT_EQ(120, registry().get<Component::BasicInfo>(me).teamId);
  EXPECT_EQ(1u, sent<RoseCommon::Packet::SrvRemoveObject>(me, Outbox::To::NearbyExceptMe).size());
  EXPECT_EQ(1u, sent<RoseCommon::Packet::SrvPlayerChar>(me, Outbox::To::NearbyExceptMe).size());

  clear();
  QuestRequests::trigger(*es, me, QuestData::hash("pvp"), std::nullopt);
  const auto& info = registry().get<Component::BasicInfo>(me);
  EXPECT_EQ(100 + info.id, info.teamId);
  EXPECT_EQ(1u, sent<RoseCommon::Packet::SrvPlayerChar>(me, Outbox::To::NearbyExceptMe).size());
}
