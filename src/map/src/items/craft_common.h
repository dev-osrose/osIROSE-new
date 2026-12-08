#pragma once

// What gems, taking apart and refining share (craft.cpp, refine.cpp,
// disassemble.cpp).

#include "combat/damage.h"
#include "entity.h"
#include "game_data.h"

#include "srv_craft_enhance_reply.h"

#include <array>
#include <cstdint>
#include <map>
#include <span>
#include <vector>

class EntitySystem;

namespace Items::craft {
constexpr size_t bag_first = 12, bag_last = 131;  // the bag's four pages, ammunition aside

// Who takes an item apart or refines it: the skill in a skill slot, or an NPC.
struct By {
  bool skill;
  uint16_t who;
};

// The skill in the slot is a crafting skill with `making` number, or the NPC
// is in view within 60 m.
bool may_craft(EntitySystem&, Entity, By, int32_t making);
// Takes `cost`, MP by skill and zuly at an NPC; false, taking nothing, when
// there is too little.
bool pay(Registry&, Entity, By, int64_t cost);
// RANDOM(n): 0 to n - 1.
uint32_t below(const Battle::Roll&, int32_t n);
// The reply, with what `slots` hold now; `reply` sends it.
RoseCommon::Packet::SrvCraftEnhanceReply reply_packet(EntitySystem&, Entity,
                                                      RoseCommon::Packet::SrvCraftEnhanceReply::CraftEnhancementResult,
                                                      const std::vector<size_t>& slots);
void reply(EntitySystem&, Entity, RoseCommon::Packet::SrvCraftEnhanceReply::CraftEnhancementResult,
           const std::vector<size_t>& slots);

// Whether the materials named for a product row are there.
enum class Materials { Ok, Wrong, Short };
struct Taken {
  Materials why = Materials::Ok;
  std::map<size_t, uint32_t> counts;  // how many each slot gives
  uint16_t quality = 0;               // the first material's
};
// The materials of the row's first `steps` steps, from `slots`, each within
// [first, end): the first of the row's raw kind (or its first item, in a row
// without one), the rest exactly their item; a stack by the row's count,
// anything else whole.
Taken materials_for(const Registry&, Entity, const GameData::Product&, std::span<const size_t> slots, size_t steps,
                    size_t first, size_t end);
// Takes what `counts` names out of the bag.
void use_materials(Registry&, Entity, const std::map<size_t, uint32_t>& counts);

void refine(EntitySystem&, Entity, By, size_t slot, std::array<uint8_t, 3> materials, const Battle::Roll&);
void disassemble(EntitySystem&, Entity, By, size_t slot, const Battle::Roll&);
}  // namespace Items::craft
