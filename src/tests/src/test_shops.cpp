#include "shops_fixture.h"

#include "cli_shop_buysell_reply.h"
#include "cmapclient.h"
#include "components/trade.h"
#include "map/trade.h"
#include "srv_trade.h"
#include "components/wishlist.h"
#include "srv_shop_close.h"
#include "srv_shop_list_reply.h"
#include "srv_shop_open.h"
#include "systems/movement.h"

// Personal shops: the wishlist, opening, closing and looking.

using namespace ShopsKit;

TEST_F(ShopsTest, AWishIsSetAndCleared) {
  Shops::set_wish(*es, ann, CliWishlistAdd::create(3, wire<CliWishlistAdd>(arrows(), 2000)));
  const auto wished = registry().get<Component::Wishlist>(ann).items[3];
  ASSERT_TRUE(wished != entt::null);
  EXPECT_EQ(5, registry().get<RoseCommon::ItemDef>(wished).id);
  EXPECT_EQ(999u, registry().get<Component::Item>(wished).count);  // a stack at most
  Shops::set_wish(*es, ann, CliWishlistAdd::create(3, CliWishlistAdd::Item{}));
  EXPECT_TRUE(registry().get<Component::Wishlist>(ann).items[3] == entt::null);
  EXPECT_FALSE(registry().valid(wished));
  // No such slot, no such item.
  Shops::set_wish(*es, ann, CliWishlistAdd::create(30, wire<CliWishlistAdd>(sword())));
  auto unknown = sword();
  unknown.id = 77;
  Shops::set_wish(*es, ann, CliWishlistAdd::create(4, wire<CliWishlistAdd>(unknown)));
  EXPECT_TRUE(registry().get<Component::Wishlist>(ann).items[4] == entt::null);
}

TEST_F(ShopsTest, OpeningIsShownAndKeepsWhatItMayOffer) {
  open();
  const auto shown = told<SrvShopOpen>(ann, Outbox::To::Nearby);
  ASSERT_EQ(1u, shown.size());
  EXPECT_EQ(10, shown[0]->get_id());
  EXPECT_EQ("Bargains", shown[0]->get_name());
  const auto& shop = registry().get<Component::Shop>(ann);
  ASSERT_EQ(2u, shop.sales.size());
  EXPECT_EQ(20u, shop.sales[1]->count);  // what it asked, less than it has
  EXPECT_EQ(2u, shop.wants.size());
  EXPECT_GT(shop.opened, 0u);
}

TEST_F(ShopsTest, WhatItMayNotOfferIsLeftOut) {
  ItemKit::put(registry(), ann, bag + 1, bound());
  auto request = CliShopOpen::create();
  CliShopOpen::ShopItem worn{}, wrong{}, tied{}, cheap{}, dear{};
  worn.set_index(3).set_item(wire<CliShopOpen>(sword())).set_price(1);          // not the bag
  wrong.set_index(bag).set_item(wire<CliShopOpen>(arrows(), 1)).set_price(1);  // not what is there
  tied.set_index(bag + 1).set_item(wire<CliShopOpen>(bound())).set_price(1);   // not to be traded
  cheap.set_index(0).set_item(wire<CliShopOpen>(arrows(), 5)).set_price(5);
  dear.set_index(1).set_item(wire<CliShopOpen>(arrows(), 5)).set_price(9);     // the same at another price
  request.set_sell_count(3).set_wishlist_count(2).set_sell_items({worn, wrong, tied}).set_wish_items({cheap, dear});
  request.set_title(std::string(80, 'x'));
  Shops::open(*es, ann, request);
  const auto& shop = registry().get<Component::Shop>(ann);
  EXPECT_TRUE(std::ranges::none_of(shop.sales, [](const auto& s) { return s.has_value(); }));
  EXPECT_EQ(1u, shop.wants.size());
  EXPECT_EQ(50u, shop.title.size());
}

TEST_F(ShopsTest, NotOpenedWhileTrading) {
  registry().emplace<Component::Trade>(ann, Component::Trade{.partner = bob, .open = true});
  open();
  EXPECT_FALSE(registry().all_of<Component::Shop>(ann));
}

TEST_F(ShopsTest, NewcomersSeeTheShop) {
  open();
  const auto seen = CMapClient::create_srv_player_char(*es, ann);
  EXPECT_EQ(SrvPlayerChar::STORE_MODE, seen.get_subFlag());
  EXPECT_EQ("Bargains", seen.get_shopTitle());
}

TEST_F(ShopsTest, ClosingIsShown) {
  open();
  Shops::close(*es, ann, CliShopClose::create());
  EXPECT_FALSE(registry().all_of<Component::Shop>(ann));
  const auto closed = told<SrvShopClose>(ann, Outbox::To::Nearby);
  ASSERT_EQ(1u, closed.size());
  EXPECT_EQ(10, closed[0]->get_id());
}

TEST_F(ShopsTest, LookingListsWhatIsLeftAndWhatTheOwnerCanPayFor) {
  open();
  zuly(ann) = 100;  // enough for the arrows wanted at 5, not the sword at 200
  look();
  const auto listed = told<SrvShopListReply>(bob);
  ASSERT_EQ(1u, listed.size());
  EXPECT_EQ(2, listed[0]->get_sell_count());
  EXPECT_EQ(1, listed[0]->get_wishlist_count());
  const auto& items = listed[0]->get_items();
  ASSERT_EQ(3u, items.size());
  EXPECT_EQ(0, items[0].get_index());
  EXPECT_EQ(300u, items[0].get_price());
  EXPECT_EQ(20u, items[1].get_item().get_data().get_count());
  EXPECT_EQ(1, items[2].get_index());
  EXPECT_TRUE(registry().get<Component::ShopSeen>(bob).owner == ann);
}

TEST_F(ShopsTest, NoShopOrTooFarIsCancelled) {
  look();
  ASSERT_EQ(1u, told<CliShopBuysellReply>(bob).size());
  EXPECT_EQ(CliShopBuysellReply::CANCELLED, told<CliShopBuysellReply>(bob)[0]->get_result());
  open();
  registry().get<Component::Position>(bob).x = 520000 + 10500;
  look();
  EXPECT_EQ(2u, told<CliShopBuysellReply>(bob).size());
}

TEST_F(ShopsTest, TheOwnerStandsStillAndCannotTrade) {
  open();
  EXPECT_FALSE(Systems::may_act(registry(), ann, RoseCommon::ePacketType::PAKCS_MOUSE_CMD));
  EXPECT_FALSE(Systems::may_act(registry(), ann, RoseCommon::ePacketType::PAKCS_ATTACK));
  EXPECT_FALSE(Systems::may_act(registry(), ann, RoseCommon::ePacketType::PAKCS_SKILL_CAST_SELF));
  EXPECT_TRUE(Systems::may_act(registry(), ann, RoseCommon::ePacketType::PAKCS_SHOP_CLOSE));
  EXPECT_TRUE(Systems::may_act(registry(), bob, RoseCommon::ePacketType::PAKCS_MOUSE_CMD));
  Trade::request(*es, bob, CliTrade::create(CliTrade::REQUEST, 10));
  ASSERT_EQ(1u, told<SrvTrade>(bob).size());
  EXPECT_EQ(SrvTrade::BUSY, told<SrvTrade>(bob)[0]->get_state());
}

TEST_F(ShopsTest, DyingOrLeavingClosesIt) {
  open();
  Shops::end(registry(), ann);
  EXPECT_FALSE(registry().all_of<Component::Shop>(ann));
  EXPECT_EQ(1u, told<SrvShopClose>(ann, Outbox::To::Nearby).size());
  Shops::end(registry(), ann);  // none open: nothing
  EXPECT_EQ(1u, told<SrvShopClose>(ann, Outbox::To::Nearby).size());
}
