#pragma once

#include "cli_shop_buy_req.h"
#include "cli_shop_close.h"
#include "cli_shop_list_req.h"
#include "cli_shop_open.h"
#include "cli_shop_sell_req.h"
#include "cli_wishlist_add.h"
#include "entity_system.h"

// Personal shops and the wishlist (Recv_cli_SET_WISHITEM,
// Recv_cli_P_STORE_*). Only bag items change
// hands; everything that moves is the giver's own item, the request only
// says which and how many.
namespace Shops {
// PAKCS_WISHLIST_ADD: one wishlist slot set; an empty item clears it.
void set_wish(EntitySystem&, Entity, const RoseCommon::Packet::CliWishlistAdd&);
// PAKCS_SHOP_OPEN: the shop opens where it stands; those around are told.
void open(EntitySystem&, Entity, const RoseCommon::Packet::CliShopOpen&);
// PAKCS_SHOP_CLOSE.
void close(EntitySystem&, Entity, const RoseCommon::Packet::CliShopClose&);
// Closing, or whatever ends it (dying, leaving, moving elsewhere): those
// around are told.
void end(Registry&, Entity);
// PAKCS_SHOP_LIST_REQ: what a shop in view sells, and wants that its owner
// can pay for.
void list(EntitySystem&, Entity, const RoseCommon::Packet::CliShopListReq&);
// PAKCS_SHOP_BUY_REQ.
void buy(EntitySystem&, Entity, const RoseCommon::Packet::CliShopBuyReq&);
// PAKCS_SHOP_SELL_REQ, which the client sends under
// PAKCS_SHOP_BUYSELL_REPLY's number.
void sell(EntitySystem&, Entity, const RoseCommon::Packet::CliShopSellReq&);
}  // namespace Shops
