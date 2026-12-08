#pragma once

#include "components/item.h"
#include "game_data.h"
#include "itemdb.h"

#include "srv_global_vars.h"

#include <cstdint>

// Store prices (CEconomy::Get_ItemBuyPRICE, Get_ItemSellPRICE, the client's
// copy): what the client shows has to be what the server charges. The
// economy is fixed, at the values clients are sent in PAKWC_GLOBAL_VARS: the
// original moved a town's prices with its population and trade.
namespace Items {
constexpr int32_t world_rate = 100;     // WORLD_RATE, 80 to 140
constexpr int32_t world_product = 100;  // WORLD_PROD, which refining divides by
constexpr int32_t town_rate = 100;      // TOWN_RATE
constexpr int32_t item_rate = 50;       // each m_btItemRATE, at its start
// The economy's version (m_dwUpdateTIME): a store trade priced with another
// is refused. Fixed, as the economy is.
constexpr uint32_t economy_time = 1;

// PAKWC_GLOBAL_VARS: the rates the client prices with, and `flags`.
RoseCommon::Packet::SrvGlobalVars global_vars(uint32_t flags);

// What a store asks for one of `item`, with no buying skill.
int64_t buy_price(const RoseCommon::ItemDef& item);
// What a store pays for one of `item` (`def`), with no selling skill.
int64_t sell_price(const Component::Item& item, const RoseCommon::ItemDef& def, const GameData& data);
}  // namespace Items
