#pragma once

#include "cli_trade.h"
#include "cli_trade_item.h"
#include "entity_system.h"

// Trading between two players (classUSER::Recv_cli_TRADE_P2P and
// Recv_cli_TRADE_P2P_ITEM). One asks, the
// other accepts; each puts up to ten items and some money on offer, every
// change shown to the other; both mark themselves ready, then done, and the
// offers are checked again and exchanged at once, or nothing moves.
namespace Trade {
// PAKCS_TRADE.
void request(EntitySystem&, Entity, const RoseCommon::Packet::CliTrade&);
// PAKCS_TRADE_ITEM: an offer in a slot (an amount of 0 takes it back).
void offer(EntitySystem&, Entity, const RoseCommon::Packet::CliTradeItem&);
// Leaving, dying or going to another map: its trade ends, the other told.
void end(Registry&, Entity);
}  // namespace Trade
