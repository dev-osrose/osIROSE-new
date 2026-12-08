#include "gtest/gtest.h"

#include "combat/player.h"
#include "components/computed_values.h"
#include "components/destination.h"
#include "components/position.h"
#include "components/two_seats.h"
#include "kit/item_kit.h"
#include "mouse/mouse_cmd.h"
#include "riding/ride.h"
#include "riding/riding.h"
#include "riding/two_seats.h"
#include "srv_toggle_move.h"

// Two seats on a cart.

using namespace ItemKit;
using namespace RoseCommon::Packet;
using RoseCommon::ItemType;
using RoseCommon::MoveMode;
using Action = CliRideRequest::RideAction;

namespace {
constexpr float x0 = 520000, y_0 = 520000;

RoseCommon::ItemDef ride_part(uint16_t id, uint8_t index, uint16_t subtype) {
  auto made = def(ItemType::ITEM_RIDING, subtype, id);
  made.part_index = index;
  return made;
}

std::shared_ptr<GameData> data() {
  auto data = std::make_shared<GameData>();
  auto engine = ride_part(101, Riding::ENGINE, 521);
  engine.move_speed = 100;
  auto legs = ride_part(201, Riding::LEGS, 531);
  legs.move_speed = 110;
  auto seat = ride_part(321, Riding::ABILITY, 551);
  seat.ability_type = Riding::seat;
  auto other = ride_part(322, Riding::ABILITY, 551);
  for (const auto& made : {ride_part(1, Riding::BODY, 511), engine, legs, seat, other}) {
    data->items[{static_cast<uint8_t>(made.type), made.id}] = made;
  }
  return data;
}

struct Pair {
  std::unique_ptr<EntitySystem> es = TestKit::entity_system(data());
  Registry& registry = es->registry();
  Entity driver = TestKit::character(*es, 501, x0, y_0);
  Entity guest = TestKit::character(*es, 502, x0 + 500, y_0);

  explicit Pair(uint16_t ability = 321) {
    for (const auto& [index, id] : std::vector<std::pair<size_t, uint16_t>>{
             {Riding::BODY, 1}, {Riding::ENGINE, 101}, {Riding::LEGS, 201}, {Riding::ABILITY, ability}}) {
      const auto part = put(registry, driver, Riding::first_slot + index,
                            es->game_data().items.at({ItemType::ITEM_RIDING, id}));
      registry.get<Component::Item>(part).life = 1000;
    }
    Riding::toggle_ride(*es, driver);
    clear();
  }
  uint16_t id(Entity e) { return registry.get<Component::BasicInfo>(e).id; }
  void send(Entity from, Action action) {
    Riding::ride_request(*es, from, CliRideRequest::create(action, id(driver), id(guest)));
  }
  void seat() {
    send(driver, Action::REQUEST);
    send(guest, Action::ACCEPT);
    clear();
  }
  template <typename Packet>
  std::vector<const Packet*> got(Entity to_whom, Outbox::To to = Outbox::To::Entity) {
    std::vector<const Packet*> found;
    for (const auto& m : registry.ctx<Outbox>().messages) {
      if (const auto* p = dynamic_cast<const Packet*>(m.packet.get()); p && m.to == to && m.entity == to_whom) {
        found.push_back(p);
      }
    }
    return found;
  }
  void clear() { registry.ctx<Outbox>().messages.clear(); }
  bool seated() {
    const auto* passenger = registry.try_get<Component::Passenger>(guest);
    const auto* carrying = registry.try_get<Component::Carrying>(driver);
    return passenger && carrying && passenger->driver == driver && carrying->guest == guest;
  }
  Component::Position& at(Entity e) { return registry.get<Component::Position>(e); }
};
}  // namespace

TEST(TwoSeats, ADriverAsksAndTheGuestRidesAlong) {
  Pair p;
  p.send(p.driver, Action::REQUEST);
  const auto asked = p.got<SrvRideRequest>(p.guest);
  ASSERT_EQ(1u, asked.size());
  EXPECT_EQ(SrvRideRequest::REQUEST, asked[0]->get_action());
  EXPECT_EQ(p.id(p.driver), asked[0]->get_owner());
  p.send(p.guest, Action::ACCEPT);
  EXPECT_TRUE(p.seated());
  EXPECT_EQ(p.at(p.driver).x, p.at(p.guest).x);  // moved into the cart
  const auto shown = p.got<SrvRideRequest>(p.driver, Outbox::To::Nearby);
  ASSERT_EQ(1u, shown.size());
  EXPECT_EQ(SrvRideRequest::ACCEPT, shown[0]->get_action());
  EXPECT_EQ(p.id(p.guest), shown[0]->get_guest());
}

TEST(TwoSeats, NoSeatNoReachOrNoRequestNoRide) {
  Pair no_seat(322);
  no_seat.seat();
  EXPECT_FALSE(no_seat.seated());

  Pair far;
  far.at(far.guest).x = x0 + 1500;
  far.send(far.driver, Action::REQUEST);
  EXPECT_TRUE(far.got<SrvRideRequest>(far.guest).empty());

  Pair unasked;
  unasked.send(unasked.guest, Action::ACCEPT);
  EXPECT_FALSE(unasked.seated());

  // Someone the driver does not see is not found.
  Pair gone;
  Riding::ride_request(*gone.es, gone.driver, CliRideRequest::create(Action::REQUEST, gone.id(gone.driver), 999));
  const auto told = gone.got<SrvRideRequest>(gone.driver);
  ASSERT_EQ(1u, told.size());
  EXPECT_EQ(SrvRideRequest::GUEST_NOT_FOUND, told[0]->get_action());
}

TEST(TwoSeats, ARefusalGoesOnlyToTheDriverWhoAsked) {
  Pair p;
  p.send(p.guest, Action::REFUSE);  // never asked
  EXPECT_TRUE(p.registry.ctx<Outbox>().messages.empty());
  p.send(p.driver, Action::REQUEST);
  p.clear();
  p.send(p.guest, Action::REFUSE);
  const auto refused = p.got<SrvRideRequest>(p.driver, Outbox::To::Nearby);
  ASSERT_EQ(1u, refused.size());
  EXPECT_EQ(SrvRideRequest::REFUSE, refused[0]->get_action());
  p.send(p.guest, Action::ACCEPT);  // the invitation is spent
  EXPECT_FALSE(p.seated());
}

TEST(TwoSeats, TheGuestGetsOutOrIsLetOut) {
  Pair out;
  out.seat();
  Player::toggle_player_move(*out.es, out.guest, CliToggleMove::create(CliToggleMove::DRIVE));
  EXPECT_FALSE(out.seated());
  EXPECT_FALSE(out.registry.all_of<Component::Passenger>(out.guest));
  EXPECT_EQ(MoveMode::RUN, out.registry.get<Component::ComputedValues>(out.guest).moveMode);
  EXPECT_EQ(1u, out.got<SrvToggleMove>(out.guest, Outbox::To::Nearby).size());  // seen to stand

  Pair off;
  off.seat();
  Riding::toggle_ride(*off.es, off.driver);
  EXPECT_FALSE(off.registry.all_of<Component::Passenger>(off.guest));
  EXPECT_FALSE(off.registry.all_of<Component::Carrying>(off.driver));
}

TEST(TwoSeats, AGuestNeitherMovesSitsNorRunsByItself) {
  Pair p;
  p.seat();
  Mouse::mouse_cmd(*p.es, p.guest, CliMouseCmd::create(0, x0 + 900, y_0, 0));
  EXPECT_FALSE(p.registry.all_of<Component::Destination>(p.guest));
  Player::toggle_player_move(*p.es, p.guest, CliToggleMove::create(CliToggleMove::SIT));
  EXPECT_EQ(MoveMode::RUN, p.registry.get<Component::ComputedValues>(p.guest).moveMode);
  EXPECT_TRUE(p.seated());
}

TEST(TwoSeats, GuestsGoWhereTheirCartsGo) {
  Pair p;
  p.seat();
  p.es->update_position(p.driver, x0 + 3000, y_0 + 200);
  Riding::carry_passengers(*p.es);
  EXPECT_EQ(x0 + 3000, p.at(p.guest).x);
  EXPECT_EQ(y_0 + 200, p.at(p.guest).y);
  // A cart on another map lets its guest out.
  p.at(p.driver).map = p.at(p.guest).map + 1;
  Riding::carry_passengers(*p.es);
  EXPECT_FALSE(p.seated());
  EXPECT_FALSE(p.registry.all_of<Component::Passenger>(p.guest));
}

TEST(TwoSeats, NewcomersSeeTheGuestInTheCart) {
  Pair p;
  EXPECT_FALSE(Riding::seated(p.registry, p.driver));
  p.seat();
  for (const auto shown : {p.driver, p.guest}) {
    const auto seated = Riding::seated(p.registry, shown);
    ASSERT_TRUE(seated);
    EXPECT_EQ(SrvRideRequest::ACCEPT, seated->get_action());
    EXPECT_EQ(p.id(p.driver), seated->get_owner());
    EXPECT_EQ(p.id(p.guest), seated->get_guest());
  }
}
