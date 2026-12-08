#pragma once

#include "entity.h"

#include "cli_store_trade_req.h"

class EntitySystem;

// Buying from and selling to townspeople (classUSER::Recv_cli_STORE_TRADE_REQ).
// A trade is refused as a whole if the client priced it with another
// economy, the NPC is not in view or has no store, sells only to a union's
// members, or stands too far off. Otherwise what is sold goes first, each for
// what the store pays, then what is bought, each for what the store asks,
// until the money runs out (the rest refused with NO_MONEY). What does not
// fit in the bag is not bought. The client is told its money and every slot
// that changed.
namespace Items {
constexpr float trade_reach = 6000.f;  // MAX_TRADE_DISTANCE
constexpr size_t deal_window = 10;     // TOTAL_DEAL_INVENTORY: buys, and sells, a trade has at most

void store_trade(EntitySystem&, Entity, const RoseCommon::Packet::CliStoreTradeReq&);
}  // namespace Items
