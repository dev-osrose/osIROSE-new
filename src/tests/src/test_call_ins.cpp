#include "gtest/gtest.h"

#include "components/caller.h"
#include "components/mob.h"
#include "components/owner.h"
#include "components/position.h"
#include "kit/ai_kit.h"
#include "kit/npc_kit.h"
#include "systems/call_in.h"

#include <cmath>

// Monsters calling others in from their scripts (Create_PET,
// RegenCharacter): one of an NPC row around itself, its attacker or its
// target; its owner the caller with "master"; from the Dead pattern, 3
// seconds later and without one.

using namespace std::chrono_literals;
using Systems::Ai::Event;

namespace {
constexpr uint16_t caller_id = 4000, player_id = 4001;
constexpr uint16_t kin = 210, not_a_monster = 211;

std::string world_rows() {
  return NpcKit::row(kin, {{"level", 5}, {"hp", 20}}) +
         NpcKit::row(not_a_monster, {{"level", 5}, {"hp", 20}, {"npc_type", 900}});
}

struct Den {
  Den(const std::string& event, const std::string& actions) {
    auto data = std::make_shared<GameData>();
    data->ai = Ai::scripts_from_json(nlohmann::json::parse(AiKit::script(AiKit::pattern(event, "[]", actions))));
    es = NpcKit::entity_system(std::move(data), world_rows());
    registry = &es->registry();
    me = AiKit::monster(*registry, caller_id, 520000, 520000);
    player = AiKit::player(*registry, player_id, 530000, 520000);
    Systems::Ai::awaken(*registry, me, 1, AiKit::t0, AiKit::fixed(1));
  }
  std::unique_ptr<EntitySystem> es;
  Registry* registry = nullptr;
  Entity me = entt::null, player = entt::null;
  void on(Event event) { Systems::Ai::react(*registry, me, event, player, 10, AiKit::t0, AiKit::fixed(1)); }
  void arrive(std::chrono::milliseconds after = 0ms) { Systems::CallIn::arrive(*es, AiKit::t0 + after); }
  std::vector<Entity> called() {
    std::vector<Entity> found;
    for (const auto [e, mob] : registry->view<const Component::Mob>().each()) {
      if (mob.id == kin || mob.id == not_a_monster) found.push_back(e);
    }
    return found;
  }
  float apart(Entity a, Entity b) {
    const auto& p = registry->get<Component::Position>(a);
    const auto& q = registry->get<Component::Position>(b);
    return std::max(std::abs(p.x - q.x), std::abs(p.y - q.y));
  }
};
}  // namespace

TEST(CallIns, TheScriptsReadTheFourActions) {
  const auto scripts = Ai::scripts_from_json(nlohmann::json::parse(AiKit::script(AiKit::pattern("Dead", "[]", R"([
      {"Type": "SpawnMonster", "Monster": 701},
      {"Type": "SpawnMonsterWithMasterType", "Monster": 306, "IsMaster": true},
      {"Type": "SpawnMonsterAtPosition", "Monster": 408, "Position": "Attacker", "Distance": 4},
      {"Type": "SpawnMonsterAtPositionWithMasterType", "Monster": 53, "Position": "Target", "Distance": 5,
       "IsMaster": false}])"))));
  const auto& a = scripts.at(1).on(Event::Dead).at(0).actions;
  ASSERT_EQ(4u, a.size());
  using T = Ai::Action::Type;
  EXPECT_EQ(T::SpawnMonster, a[0].type);
  EXPECT_EQ(701, a[0].value);
  EXPECT_FALSE(a[0].more);
  EXPECT_EQ(Ai::Around::Self, a[0].around);
  EXPECT_EQ(150, a[0].distance);  // centimeters
  EXPECT_TRUE(a[1].more);
  EXPECT_EQ(Ai::Around::Attacker, a[2].around);
  EXPECT_EQ(400, a[2].distance);  // meters
  EXPECT_EQ(Ai::Around::Target, a[3].around);
  EXPECT_EQ(5, a[3].distance);  // as written: centimetres
  EXPECT_FALSE(a[3].more);
}

TEST(CallIns, OneComesBesideItWithoutAnOwner) {
  Den d("Damaged", R"([{"Type": "SpawnMonster", "Monster": 210}])");
  d.on(Event::Damaged);
  d.arrive();
  const auto called = d.called();
  ASSERT_EQ(1u, called.size());
  EXPECT_LE(d.apart(called[0], d.me), 150.f);
  EXPECT_FALSE(d.registry->all_of<Component::Caller>(called[0]));
  EXPECT_FALSE(d.registry->all_of<Component::Owner>(called[0]));  // no spawn point's
}

TEST(CallIns, WithMasterItsCallerOwnsIt) {
  Den d("Damaged", R"([{"Type": "SpawnMonsterWithMasterType", "Monster": 210, "IsMaster": true}])");
  d.on(Event::Damaged);
  d.arrive();
  const auto called = d.called();
  ASSERT_EQ(1u, called.size());
  ASSERT_TRUE(d.registry->all_of<Component::Caller>(called[0]));
  EXPECT_EQ(d.me, d.registry->get<Component::Caller>(called[0]).owner);
}

TEST(CallIns, AroundItsAttackerWithinItsMeters) {
  Den d("Damaged", R"([{"Type": "SpawnMonsterAtPosition", "Monster": 210, "Position": "Attacker", "Distance": 4}])");
  d.on(Event::Damaged);
  d.arrive();
  const auto called = d.called();
  ASSERT_EQ(1u, called.size());
  EXPECT_LE(d.apart(called[0], d.player), 400.f);
}

TEST(CallIns, FromTheDeadThreeSecondsLaterAndOwnerless) {
  Den d("Dead", R"([{"Type": "SpawnMonsterWithMasterType", "Monster": 210, "IsMaster": true}])");
  d.on(Event::Dead);
  d.arrive(2900ms);
  EXPECT_TRUE(d.called().empty());
  d.arrive(3s);
  const auto called = d.called();
  ASSERT_EQ(1u, called.size());
  EXPECT_FALSE(d.registry->all_of<Component::Caller>(called[0]));
  d.arrive(4s);
  EXPECT_EQ(1u, d.called().size());  // once
}

TEST(CallIns, NothingButMonsters) {
  Den d("Damaged", R"([{"Type": "SpawnMonster", "Monster": 211}])");
  d.on(Event::Damaged);
  d.arrive();
  EXPECT_TRUE(d.called().empty());
}
