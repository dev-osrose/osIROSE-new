#include "gtest/gtest.h"

#include "cmapclient.h"
#include "components/states.h"
#include "kit/ai_kit.h"
#include "kit/test_kit.h"
#include "skills/effects.h"

// Those who come into view see the states on a player or monster: the
// status flags and the values after them (Add_ADJ_STATUS).

using namespace std::chrono_literals;
namespace Kind = Effects::Kind;

namespace {
constexpr uint16_t monster_id = 900;

void put(Registry& registry, Entity on, uint16_t kind, int32_t value) {
  Effects::apply(registry.get_or_emplace<Component::States>(on), kind, false,
                 {1, 1, value, Effects::Clock::now() + 1h});
}
}  // namespace

TEST(ShownStates, ANewcomerSeesAPlayersStatesAndTheirValues) {
  auto es = TestKit::entity_system(std::make_shared<GameData>());
  auto& registry = es->registry();
  const auto me = TestKit::character(*es, 1);
  put(registry, me, Kind::INC_MAX_HP, 300);
  put(registry, me, Kind::DEC_ATTACK_SPEED, 15);
  put(registry, me, Kind::INC_DEFENCE, 40);  // shown by its flag alone
  const auto packet = CMapClient::create_srv_player_char(*es, me);
  EXPECT_EQ(Effects::flags(registry.get<Component::States>(me)), packet.get_statusFlag());
  EXPECT_EQ((std::vector<int16_t>{300, 15}), packet.get_statusValues());
}

TEST(ShownStates, ANewcomerSeesAMonstersStates) {
  auto es = TestKit::entity_system(std::make_shared<GameData>());
  auto& registry = es->registry();
  const auto mob = AiKit::monster(registry, monster_id, 520000, 520000);
  put(registry, mob, Kind::DEC_MOVE_SPEED, 50);
  put(registry, mob, Kind::SLEEP, 0);
  const auto packet = CMapClient::create_srv_mob_char(*es, mob);
  EXPECT_EQ(Effects::flags(registry.get<Component::States>(mob)), packet.get_statusFlag());
  EXPECT_NE(0u, packet.get_statusFlag() & Effects::flag(Kind::SLEEP));
  EXPECT_EQ((std::vector<int16_t>{50}), packet.get_statusValues());
}

TEST(ShownStates, NoStatesShowNothing) {
  auto es = TestKit::entity_system(std::make_shared<GameData>());
  const auto mob = AiKit::monster(es->registry(), monster_id, 520000, 520000);
  const auto packet = CMapClient::create_srv_mob_char(*es, mob);
  EXPECT_EQ(0u, packet.get_statusFlag());
  EXPECT_TRUE(packet.get_statusValues().empty());
}
