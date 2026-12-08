#pragma once

#include "combat/damage.h"
#include "entity.h"

#include "cli_equip_item_ride.h"

class EntitySystem;

// Mounting ride parts, getting on and off, fuel and the cart's wear
// (Recv_cli_ASSEMBLE_RIDE_ITEM, SetCMD_TOGGLE DRIVE, Dec_EngineLife,
// Dec_WeaponLife and Save_Damage while riding).
namespace Riding {
// PAKCS_EQUIP_ITEM_RIDE: a part from the riding page into its slot, or (bag
// slot 0) back, not while riding. The owner sees the cart's health.
void mount_part(EntitySystem&, Entity, const RoseCommon::Packet::CliEquipItemRide&);
// PAKCS_TOGGLE_MOVE DRIVE: on the cart (using fuel), or off it. Either ends
// a fight.
void toggle_ride(EntitySystem&, Entity);
// A fuel item: `value` x 10 more fuel in the mounted engine; whether there
// was one.
bool refuel(Registry&, Entity, int32_t value);
// On a map that refuses the cart, off it without a word: the client does
// the same.
void arrive(Registry&, Entity);
// A swing from the cart: the engine uses its fuel, and the arms wear one life
// when RANDOM(710) + 1 >= durability + 600.
void wear_cart(Registry&, Entity, const Battle::Roll&);
// A rider hit for `damage`: one time in four the body, the legs or the arms
// wear one life when 1 + RANDOM(120) >= durability + 10 - damage x 0.1.
void wear_cart_parts(Registry&, Entity, int32_t damage, const Battle::Roll&);
}  // namespace Riding
