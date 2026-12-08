#pragma once

#include "entity.h"

#include "cli_ride_request.h"
#include "srv_ride_request.h"

#include <optional>

class EntitySystem;

// Two seats on a cart (Recv_cli_CART_RIDE, UpdateCartGuest): a driver whose
// ability part is a seat asks a player within 10 m along; the guest, on
// foot, sits in and goes where the cart goes. A teleport, a logout or
// either getting off lets the guest out.
namespace Riding {
constexpr float seat_reach = 1000;
constexpr uint16_t seat = 1;  // PAT_ITEM_ABILITY_TYPE of a seat

// PAKCS_RIDE_REQUEST: asking along, accepting, refusing.
void ride_request(EntitySystem&, Entity, const RoseCommon::Packet::CliRideRequest&);
bool passenger(const Registry&, Entity);
// Lets out whoever `entity` carries or is carried by; those in view see the
// guest stand.
void let_out(Registry&, Entity);
// Guests go where their carts go; one on another map is let out.
void carry_passengers(EntitySystem&);
// What a client that is shown `entity` also needs: its guest, or its driver,
// seated.
std::optional<RoseCommon::Packet::SrvRideRequest> seated(const Registry&, Entity);
}  // namespace Riding
