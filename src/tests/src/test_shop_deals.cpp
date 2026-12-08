#include "shops_fixture.h"

#include "cli_shop_buysell_reply.h"
#include "srv_set_money_and_item.h"

// Buying from a personal shop and selling to one:
// what moves is the giver's own item, money the other way, 64-bit.

using namespace ShopsKit;
using Result = CliShopBuysellReply::ShopBuySellResult;

namespace {
class ShopDealsTest : public ShopsTest {
 protected:
  void buy(std::initializer_list<std::pair<uint8_t, CliShopBuyReq::Item>> asked, Entity who = entt::null) {
    std::vector<CliShopBuyReq::ShopBuyItem> items;
    for (const auto& [slot, item] : asked) {
      CliShopBuyReq::ShopBuyItem i{};
      i.set_index(slot).set_item(item);
      items.push_back(i);
    }
    auto request = CliShopBuyReq::create(10, static_cast<uint8_t>(items.size()));
    request.set_items(items);
    Shops::buy(*es, who == entt::null ? bob : who, request);
  }
  void sell(uint8_t wish, uint8_t from, const CliShopSellReq::Item& item) {
    CliShopSellReq::ShopSellItem i{};
    i.set_wishlist_index(wish).set_inventory_index(from).set_item(item);
    auto request = CliShopSellReq::create(10, 1);
    request.set_items({i});
    Shops::sell(*es, bob, request);
  }
  Result result(Entity to) const { return told<CliShopBuysellReply>(to).back()->get_result(); }
  bool holds(Entity who, Entity item) {
    const auto& items = registry().get<Component::Inventory>(who).items;
    return std::ranges::find(items, item) != items.end();
  }
  uint32_t count_of(Entity who, uint16_t id) {
    uint32_t n = 0;
    for (const auto e : registry().get<Component::Inventory>(who).items) {
      if (e != entt::null && registry().get<RoseCommon::ItemDef>(e).id == id) n += registry().get<Component::Item>(e).count;
    }
    return n;
  }
};
}  // namespace

TEST_F(ShopDealsTest, BuyingMovesTheItemAndTheMoney) {
  open();
  look();
  forget();
  buy({{0, wire<CliShopBuyReq>(sword())}, {1, wire<CliShopBuyReq>(arrows(), 15)}});
  EXPECT_TRUE(holds(bob, blade));
  EXPECT_FALSE(holds(ann, blade));
  EXPECT_EQ(15u, count_of(bob, 5));
  EXPECT_EQ(35u, count_of(ann, 5));
  EXPECT_EQ(1000 - 300 - 105, zuly(bob));
  EXPECT_EQ(1000 + 300 + 105, zuly(ann));
  EXPECT_EQ(Result::BUY_ALL, result(bob));
  EXPECT_EQ(Result::BUY_ALL, result(ann));  // its slots changed
  const auto slots = told<CliShopBuysellReply>(bob).back()->get_items();
  ASSERT_EQ(2u, slots.size());
  EXPECT_EQ(5u, slots[1].get_item().get_data().get_count());  // 5 of the 20 left
  EXPECT_FALSE(registry().get<Component::Shop>(ann).sales[0]);
  EXPECT_EQ(1u, told<SrvSetMoneyAndItem>(bob).size());
  EXPECT_EQ(1u, told<SrvSetMoneyAndItem>(ann).size());
}

TEST_F(ShopDealsTest, MoreThanIsLeftIsPartAndSoldOutIsPart) {
  open();
  look();
  buy({{1, wire<CliShopBuyReq>(arrows(), 25)}});
  EXPECT_EQ(20u, count_of(bob, 5));
  EXPECT_EQ(Result::BUY_PARTIAL, result(bob));
  buy({{1, wire<CliShopBuyReq>(arrows(), 1)}});
  EXPECT_EQ(Result::BUY_PARTIAL, result(bob));
  EXPECT_EQ(20u, count_of(bob, 5));
}

TEST_F(ShopDealsTest, NothingWithoutTheMoneyTheRoomOrALook) {
  open();
  buy({{0, wire<CliShopBuyReq>(sword())}});  // never looked
  EXPECT_EQ(Result::CANCELLED, result(bob));
  look();
  zuly(bob) = 299;
  buy({{0, wire<CliShopBuyReq>(sword())}});
  EXPECT_TRUE(holds(ann, blade));
  zuly(bob) = 1000;
  for (size_t slot = bag; slot < bag + 30; ++slot) ItemKit::put(registry(), bob, slot, bound());
  buy({{0, wire<CliShopBuyReq>(sword())}});
  EXPECT_TRUE(holds(ann, blade));
  EXPECT_EQ(1000, zuly(bob));
}

TEST_F(ShopDealsTest, AnItemChangedOrGoneSinceIsNotSold) {
  open();
  look();
  registry().get<Component::Item>(blade).refine = 5;  // not the item listed
  buy({{0, wire<CliShopBuyReq>(sword())}});
  EXPECT_TRUE(holds(ann, blade));
  EXPECT_EQ(1000, zuly(bob));
}

TEST_F(ShopDealsTest, NotFromOnesOwnShop) {
  open();
  look(ann);
  buy({{0, wire<CliShopBuyReq>(sword())}}, ann);
  EXPECT_EQ(1000, zuly(ann));
}

TEST_F(ShopDealsTest, SellingToAWantMovesItAndShrinksIt) {
  const auto mine = ItemKit::put(registry(), bob, uses, arrows());
  registry().get<Component::Item>(mine).count = 30;
  open();
  look();
  sell(1, uses, wire<CliShopSellReq>(arrows(), 12));
  EXPECT_EQ(30u - 10u, count_of(bob, 5));
  EXPECT_EQ(50u + 10u, count_of(ann, 5));
  EXPECT_EQ(1000 + 50, zuly(bob));
  EXPECT_EQ(1000 - 50, zuly(ann));
  EXPECT_EQ(Result::SELL_PARTIAL, result(bob));
  EXPECT_EQ(1u, registry().get<Component::Shop>(ann).wants.size());  // the arrows done
}

TEST_F(ShopDealsTest, EquipmentSoldMustBeAsGoodAsWanted) {
  const auto worse = ItemKit::put(registry(), bob, bag, sword());
  registry().get<Component::Item>(worse).refine = 1;  // the want asks grade 2
  open();
  look();
  sell(0, bag, wire<CliShopSellReq>(sword()));
  EXPECT_TRUE(holds(bob, worse));
  registry().get<Component::Item>(worse).refine = 3;
  sell(0, bag, wire<CliShopSellReq>(sword()));
  EXPECT_TRUE(holds(ann, worse));
  EXPECT_EQ(1000 + 200, zuly(bob));
  EXPECT_EQ(Result::SELL_ALL, result(bob));
  EXPECT_EQ(1u, registry().get<Component::Shop>(ann).wants.size());
}

TEST_F(ShopDealsTest, NotFromWhatIsWorn) {
  const auto worn = ItemKit::put(registry(), bob, 7, sword());  // the right hand
  registry().get<Component::Item>(worn).refine = 3;
  open();
  look();
  sell(0, 7, wire<CliShopSellReq>(sword()));
  EXPECT_TRUE(holds(bob, worn));
  EXPECT_EQ(1000, zuly(bob));
}
