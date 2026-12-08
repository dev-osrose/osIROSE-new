#include "gtest/gtest.h"

#include "kit/test_kit.h"

#include "cli_attack.h"
#include "cli_drop_item.h"
#include "cli_mouse_cmd.h"
#include "cli_stat_add_req.h"
#include "cli_stop_moving.h"
#include "components/destination.h"
#include "packetfactory.h"
#include "systems/movement.h"

#include <cmath>
#include <vector>

using namespace std::chrono_literals;
using Systems::Clock;

namespace {
constexpr float start = 520000;

Entity walker(Registry& registry, uint16_t speed = 500) {
  const auto entity = TestKit::player(registry);
  registry.emplace<Component::Position>(entity, start, start, uint16_t{0}, uint16_t{1}, uint16_t{1});
  registry.emplace<Component::ComputedValues>(entity).runSpeed = speed;
  return entity;
}

// A packet as a client sends it, through the EntitySystem's dispatch.
template <typename Packet>
void send(EntitySystem& es, Entity entity, const Packet& packet) {
  static const bool registered = (RoseCommon::register_recv_packets(), true);
  (void)registered;
  std::vector<uint8_t> buffer;
  packet.write_to_vector(buffer);
  es.dispatch_packet(entity, RoseCommon::fetchPacket(buffer.data()));
}

void run_queued(EntitySystem& es) {
  es.add_task([](EntitySystem& self) { self.stop(); });
  es.run();
}
}  // namespace

TEST(Movement, AStopNearWhereTheServerHasThePlayerIsBelieved) {
  auto registry = TestKit::registry();
  const auto player = walker(registry);
  EXPECT_TRUE(Systems::believe_stop(registry, player, start + 600, start, Clock::now()));
}

TEST(Movement, AStopFarFromWhereTheServerHasThePlayerIsNot) {
  auto registry = TestKit::registry();
  const auto player = walker(registry);
  EXPECT_FALSE(Systems::believe_stop(registry, player, start + 5000, start, Clock::now()));
  EXPECT_FALSE(Systems::believe_stop(registry, player, NAN, start, Clock::now()));
}

// Each stop just within the tolerance of the last would otherwise move a
// character anywhere at once.
TEST(Movement, StopsShareOneBudget) {
  auto registry = TestKit::registry();
  const auto player = walker(registry);
  const auto now = Clock::now();
  EXPECT_TRUE(Systems::believe_stop(registry, player, start + 900, start, now));
  registry.get<Component::Position>(player).x = start + 900;  // as the handler moves it
  EXPECT_FALSE(Systems::believe_stop(registry, player, start + 1800, start, now));
}

TEST(Movement, TheBudgetGrowsBackAtMoveSpeed) {
  auto registry = TestKit::registry();
  const auto player = walker(registry, 500);
  const auto now = Clock::now();
  EXPECT_TRUE(Systems::believe_stop(registry, player, start + 1000, start, now));
  registry.get<Component::Position>(player).x = start + 1000;
  EXPECT_FALSE(Systems::believe_stop(registry, player, start + 1600, start, now + 1s));  // 5 m back, 6 m asked
  EXPECT_TRUE(Systems::believe_stop(registry, player, start + 1500, start, now + 1s));
}

TEST(Movement, WalkingSpendsTheSameBudget) {
  auto registry = TestKit::registry();
  const auto player = walker(registry);
  const auto now = Clock::now();
  EXPECT_TRUE(Systems::believe_stop(registry, player, start, start, now));  // the budget is there now
  Systems::spent_moving(registry, player, 800);
  EXPECT_FALSE(Systems::believe_stop(registry, player, start + 500, start, now));
}

TEST(Movement, TheStopHandlerKeepsTheServersPlaceForAFarStop) {
  const auto es = TestKit::entity_system();
  const auto player = TestKit::character(*es, 1, start, start);
  send(*es, player, RoseCommon::Packet::CliStopMoving::create(start + 300, start, 0));
  send(*es, player, RoseCommon::Packet::CliStopMoving::create(start + 90000, start + 90000, 0));
  run_queued(*es);
  EXPECT_EQ(start + 300, es->get_component<Component::Position>(player).x);
}

TEST(Movement, TheDeadLieStill) {
  const auto es = TestKit::entity_system();
  const auto player = TestKit::character(*es, 1, start, start);
  const auto other = TestKit::character(*es, 2, start + 100, start);
  es->get_component<Component::Life>(player).hp = 0;
  const auto points = es->get_component<Component::BasicInfo>(player).statPoints;

  send(*es, player, RoseCommon::Packet::CliMouseCmd::create(0, start + 500, start, 0));
  send(*es, player, RoseCommon::Packet::CliStopMoving::create(start + 300, start, 0));
  send(*es, player, RoseCommon::Packet::CliAttack::create(2));
  send(*es, player, RoseCommon::Packet::CliDropItem::create(0, 10));
  send(*es, player, RoseCommon::Packet::CliStatAddReq::create(RoseCommon::Packet::CliStatAddReq::STR));
  run_queued(*es);

  EXPECT_FALSE(es->has_component<Component::Destination>(player));
  EXPECT_EQ(start, es->get_component<Component::Position>(player).x);
  EXPECT_EQ(1000, es->get_component<Component::Inventory>(player).zuly);
  EXPECT_EQ(points, es->get_component<Component::BasicInfo>(player).statPoints);
  (void)other;
}

TEST(Movement, MovingStandsASittingPlayerUp) {
  auto registry = TestKit::registry();
  const auto player = walker(registry);
  registry.get<Component::ComputedValues>(player).moveMode = RoseCommon::MoveMode::SITTING;
  EXPECT_TRUE(Systems::may_act(registry, player, RoseCommon::ePacketType::PAKCS_MOUSE_CMD));
  EXPECT_NE(RoseCommon::MoveMode::SITTING, registry.get<Component::ComputedValues>(player).moveMode);
}
