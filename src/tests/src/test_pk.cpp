#include "gtest/gtest.h"

#include "components/invincible.h"
#include "kit/ai_kit.h"
#include "kit/test_kit.h"
#include "entity_system.h"
#include "pk.h"
#include "srv_global_flags.h"

// Each map's PK flag and players fighting players by it.

using namespace AiKit;

namespace {
// A registry for map 20, PK as `on`.
Registry on_map_20(bool on, const std::string& rows = "[]") {
  auto registry = AiKit::registry(rows);
  registry.set<Pk::Flag>(uint16_t{20}, on);
  return registry;
}

std::vector<const RoseCommon::Packet::SrvGlobalFlags*> flags_sent(Registry& registry) {
  std::vector<const RoseCommon::Packet::SrvGlobalFlags*> found;
  for (const auto& m : registry.ctx<Outbox>().messages) {
    const auto* p = dynamic_cast<const RoseCommon::Packet::SrvGlobalFlags*>(m.packet.get());
    if (p && m.to == Outbox::To::Map) found.push_back(p);
  }
  return found;
}
}  // namespace

TEST(Pk, OnFromTheStartWherePvpStateIsOneOrTwo) {
  static_assert(!Pk::from_start(0) && Pk::from_start(1) && Pk::from_start(2) && !Pk::from_start(11));
  auto data = std::make_shared<GameData>();
  data->pvp = {{5, 2}, {15, 11}};
  for (const auto& [map, on] : {std::pair<uint16_t, bool>{5, true}, {15, false}, {1, false}}) {
    auto registry = TestKit::registry(data);
    Pk::start(registry, map);
    EXPECT_EQ(on, Pk::on(registry)) << map;
    EXPECT_EQ(on ? Pk::pk_allowed : 0u, Pk::flags(registry)) << map;
  }
  EXPECT_FALSE(Pk::on(TestKit::registry()));  // no flag: off
}

TEST(Pk, TheEntitySystemStartsItsMapsFlag) {
  auto data = std::make_shared<GameData>();
  data->pvp = {{1, 1}};
  auto es = TestKit::entity_system(data);
  EXPECT_TRUE(Pk::on(es->registry()));
}

TEST(Pk, AChangeIsToldToTheMap) {
  auto registry = on_map_20(false);
  Pk::set(registry, 20, true);
  EXPECT_TRUE(Pk::on(registry));
  auto sent = flags_sent(registry);
  ASSERT_EQ(1u, sent.size());
  EXPECT_EQ(static_cast<int32_t>(Pk::pk_allowed), sent[0]->get_flags());
  Pk::set(registry, 20, true);  // unchanged: nothing sent
  EXPECT_EQ(1u, flags_sent(registry).size());
  Pk::set(registry, 21, false);  // another map's: not this one
  EXPECT_TRUE(Pk::on(registry));
  Pk::set(registry, 20, false);
  EXPECT_EQ(0, flags_sent(registry).back()->get_flags());
}

TEST(Pk, WithItPlayersFightPlayersByTeam) {
  auto off = on_map_20(false);
  EXPECT_TRUE(Teams::allied(off, AiKit::player(off, 9, 0, 0), AiKit::player(off, 10, 0, 0)));
  auto on = on_map_20(true);
  const auto a = AiKit::player(on, 9, 0, 0);
  const auto b = AiKit::player(on, 10, 0, 0);
  EXPECT_TRUE(Teams::allied(on, a, b));  // both team 2
  on.get<Component::BasicInfo>(b).teamId = 109;
  EXPECT_FALSE(Teams::allied(on, a, b));
  // An invincible GM is out of PvP: everyone's ally.
  on.emplace<Component::Invincible>(b);
  EXPECT_TRUE(Teams::allied(on, a, b));
  EXPECT_TRUE(Teams::allied(on, b, a));
}

TEST(Pk, AiActionThirtyTwoSetsItsOwnMap) {
  const auto rows = script(R"([{"On": "Stop", "Rules": [{"Conditions": [], "Actions": [
      {"Type": "SetPlayerKillFlag", "Map": 0, "IsEnabled": true}]}]},
    {"On": "Kill", "Rules": [{"Conditions": [], "Actions": [
      {"Type": "SetPlayerKillFlag", "Map": 21, "IsEnabled": false},
      {"Type": "SetPlayerKillFlag", "Map": 20, "IsEnabled": false}]}]}])");
  auto registry = on_map_20(false, rows);
  const auto mob = awake(registry, 5, 0, 0);
  registry.get<Component::Position>(mob).map = 20;
  Systems::Ai::react(registry, mob, Systems::Ai::Event::Stop, entt::null, 0, t0, fixed(1));
  EXPECT_TRUE(Pk::on(registry));
  Systems::Ai::react(registry, mob, Systems::Ai::Event::Kill, entt::null, 0, t0, fixed(1));
  EXPECT_FALSE(Pk::on(registry));
  EXPECT_EQ(2u, flags_sent(registry).size());
}

TEST(Pk, AnotherMapsFlagGoesToThatMap) {
  auto registry = on_map_20(false);
  Pk::set(registry, 21, true);
  EXPECT_FALSE(Pk::on(registry));
  EXPECT_TRUE(flags_sent(registry).empty());
  const auto& messages = registry.ctx<Outbox>().messages;
  ASSERT_EQ(1u, messages.size());
  EXPECT_EQ(Outbox::To::OtherMap, messages[0].to);
  EXPECT_EQ(21, messages[0].map);
  EXPECT_EQ(static_cast<int32_t>(Pk::pk_allowed),
            dynamic_cast<const RoseCommon::Packet::SrvGlobalFlags&>(*messages[0].packet).get_flags());
}

TEST(Pk, AnotherMapsWordSetsThisOneNotAClients) {
  auto es = TestKit::entity_system();
  auto& registry = es->registry();
  const auto player = TestKit::character(*es, 9);
  Pk::told(*es, player, RoseCommon::Packet::SrvGlobalFlags::create(Pk::pk_allowed));
  EXPECT_FALSE(Pk::on(registry));
  Pk::told(*es, entt::null, RoseCommon::Packet::SrvGlobalFlags::create(Pk::pk_allowed));
  EXPECT_TRUE(Pk::on(registry));
  EXPECT_EQ(1u, flags_sent(registry).size());
  Pk::told(*es, entt::null, RoseCommon::Packet::SrvGlobalFlags::create(0));
  EXPECT_FALSE(Pk::on(registry));
}
