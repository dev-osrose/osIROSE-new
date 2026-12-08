#pragma once

#include "entity.h"

#include <cstddef>
#include <cstdint>

// Riding carts and castle gear: the five part slots, what may be mounted,
// the cart's health and fuel (CObjAVT::SetCMD_TOGGLE DRIVE,
// Recv_cli_ASSEMBLE_RIDE_ITEM, Dec_EngineLife). A player rides while its
// move mode is DRIVE.
namespace Riding {
enum Part : size_t { BODY = 0, ENGINE, LEGS, ABILITY, ARMS, PARTS };
constexpr size_t first_slot = 135;  // INVENTORY_RIDE_ITEM0: part slot `index` is first_slot + index
constexpr size_t bag_first = 102, bag_last = 131;  // the riding page
constexpr uint16_t max_fuel = 1000;  // an engine's fuel is its life

bool riding(const Registry&, Entity);
// The ride part mounted in part slot `index`, if any.
Entity part(const Registry&, Entity, size_t index);
// Whether `item` may go in part slot `index`: a part of that slot with life
// (an engine may go on empty, to be filled), whose class and abilities the
// player has.
bool can_mount(const Registry&, Entity who, Entity item, size_t index);
// The cart's health (PatMaxHP): what the mounted parts give.
int32_t cart_max_hp(const Registry&, Entity);
// Body, engine and legs are mounted.
bool can_ride(const Registry&, Entity);
// Whether a map with riding flag `refused` refuses a body of `subtype`
// (subtype % 3: 1 a cart, 2 castle gear).
bool refused(uint16_t body_subtype, uint8_t refused);
// On its cart with an empty or no engine: it goes nowhere.
bool out_of_fuel(const Registry&, Entity);
// A rider may attack (Recv_cli_ATTACK, riding): arms that reach, fuel, and
// a weight rate under 110.
bool can_fight(const Registry&, Entity);

// The engine uses `fuel_use` of `life`: whether the client is to be told (it
// crossed a ten, or ran out), and whether it is empty.
struct Fuel {
  bool tell;
  bool empty;
};
Fuel use_fuel(uint16_t& life, uint16_t fuel_use);
}  // namespace Riding
