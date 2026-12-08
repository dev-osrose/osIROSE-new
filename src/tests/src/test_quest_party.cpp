#include "gtest/gtest.h"

#include "components/basic_info.h"
#include "components/party.h"
#include "components/position.h"
#include "entity_system.h"
#include "isc_party_warp.h"
#include "kit/test_kit.h"
#include "map/party.h"
#include "outbox.h"
#include "quests/engine.h"
#include "quests/requests.h"

// What quests see of a party (QSD conditions 005 and 015) and do with it: a
// team by the party (reward 020), the party's warp (reward 007's party
// option, CParty::Warp_USERS) taking the members on this map along and
// sending the others theirs by name.

using namespace QuestData;
using RoseCommon::Packet::CliQuestDataReq;
using RoseCommon::Packet::IscPartyWarp;

namespace {
std::shared_ptr<GameData> data() {
  auto d = std::const_pointer_cast<GameData>(TestKit::game_data());
  d->quests = Db::from_json(nlohmann::json::parse(R"([{"Patterns": [[
    {"Name": "team", "CheckNext": false, "Conditions": [], "Rewards": [{"Type": 20, "NumberType": 2}]},
    {"Name": "warp", "CheckNext": false, "Conditions": [],
     "Rewards": [{"Type": 7, "Zone": 1, "X": 530000, "Y": 530000, "PartyOption": 1}]}
  ]]}])"));
  return d;
}

class QuestPartyTest : public ::testing::Test {
 protected:
  void SetUp() override {
    es = TestKit::entity_system(data());
    me = TestKit::character(*es, 10);
    other = TestKit::character(*es, 11);
  }
  Registry& registry() { return es->registry(); }
  void party(uint32_t leader, uint8_t level, std::vector<std::pair<uint32_t, std::string>> members) {
    Component::Party party{7, leader, 0, level, 0, 10, {}};
    for (const auto& [id, name] : members) party.members.push_back({id, name});
    registry().emplace_or_replace<Component::Party>(me, party);
    registry().emplace_or_replace<Component::Party>(other, party);
  }
  bool holds(const char* json) {
    QuestEngine::Context ctx;
    QuestEngine::Selection sel;
    return QuestEngine::check(registry(), me, ctx, sel, condition_from_json(nlohmann::json::parse(json)));
  }
  void ask(const char* name) {
    QuestRequests::request(*es, me, CliQuestDataReq::create(CliQuestDataReq::TRIGGER, 0,
                                                            static_cast<int32_t>(hash(name))));
  }

  std::unique_ptr<EntitySystem> es;
  Entity me = entt::null;
  Entity other = entt::null;
};
}  // namespace

TEST_F(QuestPartyTest, APartyConditionWantsItsLevelAndMaybeTheLead) {
  const auto leader_of_level_3 = R"({"Type": 5, "IsLeader": 1, "Level": 3})";
  const auto any_member = R"({"Type": 5, "IsLeader": 0, "Level": 0})";
  EXPECT_FALSE(holds(any_member));  // in none
  party(11, 3, {{11, "Player11"}, {10, "Player10"}});
  EXPECT_TRUE(holds(any_member));
  EXPECT_FALSE(holds(leader_of_level_3));
  party(10, 2, {{10, "Player10"}, {11, "Player11"}});
  EXPECT_FALSE(holds(leader_of_level_3));
  party(10, 3, {{10, "Player10"}, {11, "Player11"}});
  EXPECT_TRUE(holds(leader_of_level_3));
}

TEST_F(QuestPartyTest, APartyCountIsItsMembers) {
  EXPECT_TRUE(holds(R"({"Type": 15, "Number1": 0, "Number2": 1})"));  // none: 0
  party(10, 1, {{10, "Player10"}, {11, "Player11"}, {30, "Far"}});
  EXPECT_TRUE(holds(R"({"Type": 15, "Number1": 2, "Number2": 4})"));
  EXPECT_FALSE(holds(R"({"Type": 15, "Number1": 4, "Number2": 6})"));
}

TEST_F(QuestPartyTest, ATeamByThePartyIsAHundredPlusItsId) {
  party(10, 1, {{10, "Player10"}, {11, "Player11"}});
  ask("team");
  EXPECT_EQ(107, registry().get<Component::BasicInfo>(me).teamId);
}

TEST_F(QuestPartyTest, APartysWarpTakesTheMembers) {
  party(10, 1, {{10, "Player10"}, {11, "Player11"}, {30, "Far"}});
  ask("warp");
  EXPECT_EQ(530000.f, registry().get<Component::Position>(me).x);
  EXPECT_EQ(530000.f, registry().get<Component::Position>(other).x);
  const IscPartyWarp* far = nullptr;
  for (const auto& m : registry().ctx<Outbox>().messages) {
    if (m.to == Outbox::To::Character && m.character == "Far") far = dynamic_cast<const IscPartyWarp*>(m.packet.get());
  }
  ASSERT_NE(nullptr, far);
  EXPECT_EQ(1, far->get_map());
  EXPECT_EQ(530000.f, far->get_y());

  // On its own map, the member goes.
  Party::warp(*es, other, IscPartyWarp::create(1, 540000.f, 540000.f));
  EXPECT_EQ(540000.f, registry().get<Component::Position>(other).x);
}
