#pragma once

#include "combat/damage.h"
#include "entity.h"

#include "cli_craft_enhance_req.h"

class EntitySystem;

// PAKCS_CRAFT_ENHANCE_REQ: a gem into a worn piece's socket
// (Proc_CRAFT_GEMMING_REQ), taking an item apart (Proc_CRAFT_BREAKUP_REQ)
// and refining (Proc_CRAFT_UPGRADE_REQ). Taking apart and refining are done
// by a crafting skill, for MP, or by an NPC within 60 m, for zuly.
namespace Items {
constexpr int32_t disassembly_making = 41;  // the crafting skills' making numbers (SKILL_POWER)
constexpr int32_t refining_making = 42;

void craft_enhance(EntitySystem&, Entity, const RoseCommon::Packet::CliCraftEnhanceReq&, const Battle::Roll&);
void craft_enhance_packet(EntitySystem&, Entity, const RoseCommon::Packet::CliCraftEnhanceReq&);
}  // namespace Items
