#pragma once

#include "entity.h"

#include "cli_equip_projectile.h"

#include <cstddef>
#include <cstdint>

class EntitySystem;

// Ammunition (Recv_cli_SET_BULLET, Dec_ShotITEM): slots 132 to 134 hold
// arrows, bullets and throwing weapons; the right-hand weapon's kind says
// which it shoots.
namespace Items {
constexpr size_t first_shot_slot = 132;
constexpr size_t shot_kinds = 3;

// Whether material of `subtype` goes in shot slot `shot` (0 arrows, 1
// bullets, 2 throwing).
bool fits_shot(size_t shot, uint16_t subtype);
// PAKCS_EQUIP_PROJECTILE: ammunition from the bag into its slot (merged
// with the same up to a full stack, else swapped), or from bag slot 0 back
// into the bag. The owner gets both slots, those in view what it shoots now.
void equip_projectile(EntitySystem&, Entity, const RoseCommon::Packet::CliEquipProjectile&);
// A weapon that shoots takes `shots` of its ammunition; false, and nothing
// taken, if there are not that many. The last one gone, those in view are
// told. Anything else that fights: true.
bool use_shots(Registry&, Entity, uint32_t shots);
// Whether there is ammunition for `shots` (Chk_ShotITEM); true for a weapon
// that does not shoot.
bool has_shots(const Registry&, Entity, uint32_t shots);
}  // namespace Items
