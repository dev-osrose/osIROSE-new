#include "gtest/gtest.h"

#include "combat/death.h"
#include "components/basic_info.h"
#include "components/inventory.h"
#include "components/item.h"
#include "components/life.h"
#include "components/trade.h"
#include "entity_system.h"
#include "kit/item_kit.h"
#include "kit/test_kit.h"
#include "map/trade.h"
#include "outbox.h"
#include "packetfactory.h"
#include "srv_set_money_and_item.h"
#include "srv_trade.h"
#include "srv_trade_item.h"

// Trading between two players.

using namespace RoseCommon::Packet;
using State = CliTrade::TradeState;
using Told = SrvTrade::TradeState;

namespace {
constexpr size_t bag = 12;  // the first bag slot

class TradeTest : public ::testing::Test {
 protected:
  void SetUp() override {
    auto arrows_def = ItemKit::def(RoseCommon::ItemType::ITEM_CONSUMABLE, 1, 5);
    arrows_def.is_stackable = true;
    es = TestKit::entity_system(TestKit::game_data({arrows_def}));
    ann = TestKit::character(*es, 10);
    bob = TestKit::character(*es, 11, 520500, 520000);
    sword = ItemKit::put(registry(), ann, bag, ItemKit::def(RoseCommon::ItemType::ITEM_WEAPON_R, 1, 1));
    arrows = ItemKit::put(registry(), bob, 42, arrows_def);
    registry().get<Component::Item>(arrows).count = 50;
  }
  Registry& registry() { return es->registry(); }
  void trade(Entity who, State state, uint16_t target, uint8_t index = 0) {
    auto p = CliTrade::create(state, target);
    p.set_index(index);
    Trade::request(*es, who, p);
  }
  void offer(Entity who, uint8_t slot, uint16_t index, uint32_t amount) {
    Trade::offer(*es, who, CliTradeItem::create(slot, index, amount));
  }
  // Ann asked Bob, Bob accepted.
  void open() {
    trade(ann, State::REQUEST, 11);
    trade(bob, State::ACCEPT, 10);
    registry().ctx<Outbox>().messages.clear();
  }
  void both(State state) {
    trade(ann, state, 11);
    trade(bob, state, 10);
  }
  template <class Packet = SrvTrade>
  std::vector<const Packet*> told(Entity to) const {
    std::vector<const Packet*> found;
    for (const auto& m : es->registry().ctx<Outbox>().messages) {
      const auto* p = dynamic_cast<const Packet*>(m.packet.get());
      if (p && m.to == Outbox::To::Entity && m.entity == to) found.push_back(p);
    }
    return found;
  }
  std::optional<Told> last(Entity to) const {
    const auto t = told(to);
    return t.empty() ? std::nullopt : std::optional{t.back()->get_state()};
  }
  int64_t zuly(Entity who) { return registry().get<Component::Inventory>(who).zuly; }

  std::unique_ptr<EntitySystem> es;
  Entity ann = entt::null, bob = entt::null, sword = entt::null, arrows = entt::null;
};
}  // namespace

TEST_F(TradeTest, AnAskIsForwardedAndAnAcceptOpensIt) {
  trade(ann, State::REQUEST, 11);
  ASSERT_EQ(Told::REQUEST, last(bob));
  EXPECT_EQ(10, told(bob).back()->get_target());
  trade(bob, State::ACCEPT, 10);
  EXPECT_EQ(Told::ACCEPT, last(ann));
  EXPECT_TRUE(registry().get<Component::Trade>(ann).open);
  EXPECT_TRUE(registry().get<Component::Trade>(bob).open);
}

TEST_F(TradeTest, AnAskIsRefusedWhenBusyTooFarOrNobody) {
  trade(ann, State::REQUEST, 99);
  EXPECT_EQ(Told::INVALID_TARGET, last(ann));
  registry().get<Component::Position>(bob).x = 520000 + 7000;
  trade(ann, State::REQUEST, 11);
  EXPECT_EQ(Told::TOO_FAR, last(ann));
  registry().get<Component::Position>(bob).x = 520500;
  const auto cid = TestKit::character(*es, 12, 520100, 520000);
  trade(cid, State::REQUEST, 11);
  trade(ann, State::REQUEST, 12);  // Cid asked Bob already
  EXPECT_EQ(Told::BUSY, last(ann));
  // Accepting what nobody asked: cancelled.
  trade(bob, State::ACCEPT, 10);
  EXPECT_EQ(Told::CANCEL, last(bob));
}

TEST_F(TradeTest, OffersAreShownAndTheSwapIsAtOnce) {
  open();
  offer(ann, 0, bag, 1);
  ASSERT_EQ(1u, told<SrvTradeItem>(bob).size());
  EXPECT_EQ(0, told<SrvTradeItem>(bob)[0]->get_slot());
  offer(ann, Component::Trade::money_slot, 0, 300);
  offer(bob, 0, 42, 20);
  both(State::READY);
  trade(ann, State::DONE, 11);
  EXPECT_TRUE(ItemKit::at(registry(), ann, bag) == sword);  // not until both
  trade(bob, State::DONE, 10);

  EXPECT_EQ(Told::DONE, last(ann));
  EXPECT_EQ(Told::DONE, last(bob));
  EXPECT_TRUE(ItemKit::at(registry(), ann, bag) == entt::null);
  EXPECT_EQ(1000 - 300, zuly(ann));
  EXPECT_EQ(1000 + 300, zuly(bob));
  EXPECT_EQ(30u, registry().get<Component::Item>(arrows).count);
  bool bob_has_sword = false;
  for (const auto e : registry().get<Component::Inventory>(bob).items) bob_has_sword |= e == sword;
  EXPECT_TRUE(bob_has_sword);
  uint32_t ann_arrows = 0;
  for (const auto e : registry().get<Component::Inventory>(ann).items) {
    if (e != entt::null && e != sword && registry().get<RoseCommon::ItemDef>(e).id == 5) {
      ann_arrows += registry().get<Component::Item>(e).count;
    }
  }
  EXPECT_EQ(20u, ann_arrows);
  ASSERT_EQ(1u, told<SrvSetMoneyAndItem>(ann).size());
  EXPECT_EQ(700, told<SrvSetMoneyAndItem>(ann)[0]->get_zuly());
  EXPECT_FALSE(registry().all_of<Component::Trade>(ann));
  EXPECT_FALSE(registry().all_of<Component::Trade>(bob));
}

// To its client, DONE means the trade is over.
TEST_F(TradeTest, AOneSidedDoneIsNotPassedOn) {
  open();
  offer(ann, 0, bag, 1);
  both(State::READY);
  registry().ctx<Outbox>().messages.clear();
  trade(ann, State::DONE, 11);
  EXPECT_TRUE(told(bob).empty());
  EXPECT_TRUE(registry().get<Component::Trade>(bob).open);
}

TEST_F(TradeTest, AChangedOfferUndoesDoneAndNothingChangesOnceReady) {
  open();
  offer(ann, 0, bag, 1);
  both(State::READY);
  trade(ann, State::DONE, 11);
  offer(bob, 0, 42, 5);  // ready: refused
  EXPECT_TRUE(told<SrvTradeItem>(ann).empty());
  trade(bob, State::NOTREADY, 10);
  EXPECT_FALSE(registry().get<Component::Trade>(ann).done);
  offer(bob, 0, 42, 5);
  EXPECT_EQ(1u, told<SrvTradeItem>(ann).size());
}

TEST_F(TradeTest, WhatCannotBeOfferedIsNot) {
  open();
  offer(ann, 0, 3, 1);       // equipped, not in the bag
  offer(ann, 11, bag, 1);    // no such trade slot
  offer(ann, 0, bag + 5, 1); // nothing there
  auto bound = ItemKit::def(RoseCommon::ItemType::ITEM_WEAPON_R, 1, 2);
  bound.usage = 0x02;        // ITEM_DONT_DROP_EXCHANGE
  ItemKit::put(registry(), ann, bag + 1, bound);
  offer(ann, 0, bag + 1, 1);
  EXPECT_TRUE(told<SrvTradeItem>(bob).empty());
  offer(ann, 0, bag, 1);
  offer(ann, 1, bag, 1);     // each bag slot once
  EXPECT_EQ(1u, told<SrvTradeItem>(bob).size());
  offer(ann, Component::Trade::money_slot, 0, 5000);  // more than it has: what it has
  ASSERT_EQ(2u, told<SrvTradeItem>(bob).size());
  EXPECT_EQ(1000u, told<SrvTradeItem>(bob)[1]->get_item().get_data().get_count());
}

TEST_F(TradeTest, WhatIsGoneSinceOrDoesNotFitStopsTheSwap) {
  open();
  offer(ann, 0, bag, 1);
  offer(bob, Component::Trade::money_slot, 0, 100);
  both(State::READY);
  // The sword went meanwhile.
  registry().get<Component::Inventory>(ann).items[bag] = entt::null;
  both(State::DONE);
  EXPECT_EQ(Told::CANCEL, last(ann));
  EXPECT_EQ(Told::CANCEL, last(bob));
  EXPECT_EQ(1000, zuly(bob));  // nothing moved
  EXPECT_FALSE(registry().all_of<Component::Trade>(ann));
}

TEST_F(TradeTest, AFullBagStopsTheSwapAndNothingMoves) {
  // Bob's equipment page is full.
  for (size_t slot = bag; slot < bag + 30; ++slot) {
    ItemKit::put(registry(), bob, slot, ItemKit::def(RoseCommon::ItemType::ITEM_WEAPON_R, 1, 3));
  }
  open();
  offer(ann, 0, bag, 1);
  offer(bob, 0, 42, 20);
  both(State::READY);
  both(State::DONE);
  EXPECT_EQ(Told::CANCEL, last(ann));
  EXPECT_TRUE(ItemKit::at(registry(), ann, bag) == sword);
  EXPECT_TRUE(ItemKit::at(registry(), bob, 42) == arrows);
  EXPECT_EQ(50u, registry().get<Component::Item>(arrows).count);
}

TEST_F(TradeTest, CancellingDyingOrLeavingEndsItForBoth) {
  open();
  trade(ann, State::CANCEL, 11);
  EXPECT_EQ(Told::CANCEL, last(bob));
  EXPECT_FALSE(registry().all_of<Component::Trade>(bob));
  open();
  Trade::end(registry(), bob);
  EXPECT_EQ(Told::CANCEL, last(ann));
  EXPECT_EQ(11, told(ann).back()->get_target());
  EXPECT_FALSE(registry().all_of<Component::Trade>(ann));
}

TEST_F(TradeTest, DyingEndsIt) {
  open();
  Battle::player_killed(registry(), ann, entt::null);
  EXPECT_EQ(Told::CANCEL, last(bob));
  EXPECT_FALSE(registry().all_of<Component::Trade>(bob));
}

TEST(TradePackets, TheMapServerReadsThem) {
  RoseCommon::register_recv_packets();
  std::vector<uint8_t> buffer;
  CliTrade::create(CliTrade::REQUEST, 7).write_to_vector(buffer);
  EXPECT_NE(nullptr, RoseCommon::fetchPacket(buffer.data()));
  buffer.clear();
  CliTradeItem::create(0, 12, 1).write_to_vector(buffer);
  EXPECT_NE(nullptr, RoseCommon::fetchPacket(buffer.data()));
}

TEST_F(TradeTest, WhatStacksGoesOnTheSameStack) {
  const auto mine = ItemKit::put(registry(), ann, 50, registry().get<RoseCommon::ItemDef>(arrows));
  registry().get<Component::Item>(mine).count = 10;
  open();
  offer(bob, 3, 42, 50);  // the whole stack
  both(State::READY);
  both(State::DONE);
  EXPECT_EQ(Told::DONE, last(ann));
  EXPECT_TRUE(ItemKit::at(registry(), ann, 50) == mine);
  EXPECT_EQ(60u, registry().get<Component::Item>(mine).count);
  EXPECT_TRUE(ItemKit::at(registry(), bob, 42) == entt::null);
  EXPECT_FALSE(registry().valid(arrows));
}
