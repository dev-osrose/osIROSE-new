#pragma once

#include "combat/damage.h"
#include "entity.h"

#include "cli_appraisal_req.h"
#include "cli_repair_npc.h"
#include "cli_repair_use_item.h"

#include <cstdint>

class EntitySystem;

// Wear, repairs and appraisal (Dec_WeaponLife, Save_Damage,
// Recv_cli_REPAIR_FROM_NPC, Recv_cli_USE_ITEM_TO_REPAIR,
// Recv_cli_APPRAISAL_REQ). Worn equipment loses life as it is used; at 0 it
// gives nothing until mended. Mending brings it to full life, at an NPC for
// a fee or with a repair tool (a plain one costs some durability).
namespace Items {
constexpr uint16_t full_life = 1000;    // MAX_ITEM_LIFE
constexpr float repair_reach = 6000.f;  // MAX_TRADE_DISTANCE

// An NPC's fee for mending (Recv_cli_REPAIR_FROM_NPC).
int64_t npc_repair_fee(uint32_t base_price, uint8_t durability, uint16_t life);
// The appraisal fee (CCal::GetMoney_WhenAPPRAISAL).
int64_t appraisal_fee(uint32_t base_price, uint8_t durability);
// What a plain tool costs the item in durability, for `roll` 0 to 99.
uint8_t tool_durability_cost(uint16_t life, uint8_t durability, uint32_t roll);
// Which worn slot a hit wears, for `roll` 1 to 100 (Save_Damage).
size_t hit_slot(uint32_t roll, bool shield);

// One life off the item in `slot`; the client hears of every tenth.
void wear(Registry&, Entity, size_t slot);
// A player's swing: its weapon wears now and then.
void wear_weapon(Registry&, Entity, const Battle::Roll&);
// A player hit for `damage`: now and then a worn piece wears.
void wear_armour(Registry&, Entity, int32_t damage, const Battle::Roll&);

void repair_at_npc(EntitySystem&, Entity, const RoseCommon::Packet::CliRepairNpc&);
void repair_with_tool(EntitySystem&, Entity, const RoseCommon::Packet::CliRepairUseItem&, const Battle::Roll&);
void repair_with_tool_packet(EntitySystem&, Entity, const RoseCommon::Packet::CliRepairUseItem&);
void appraise(EntitySystem&, Entity, const RoseCommon::Packet::CliAppraisalReq&);
}  // namespace Items
