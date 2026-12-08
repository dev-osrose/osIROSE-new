#pragma once

#include "combat/damage.h"
#include "entity.h"

#include "cli_craft_req.h"
#include "cli_craft_status.h"

class EntitySystem;

// Making items with a making skill (PAKCS_CRAFT_REQ, the original's
// Recv_cli_CREATE_ITEM_REQ), and how crafting ended (PAKCS_CRAFT_STATUS).
namespace Items {
// The skill's cost is paid first, as the client takes it off when it asks;
// then each step of the product row uses its material.
void make_item(EntitySystem&, Entity, const RoseCommon::Packet::CliCraftReq&, const Battle::Roll&);
void make_item_packet(EntitySystem&, Entity, const RoseCommon::Packet::CliCraftReq&);
// Those in view see how refining ended; how making did, the Taiwan build
// does not pass on.
void craft_report(EntitySystem&, Entity, const RoseCommon::Packet::CliCraftStatus&);
}  // namespace Items
