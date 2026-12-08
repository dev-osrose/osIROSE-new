#pragma once

#include "isc_revive_protection.h"
#include "cli_revive_req.h"
#include "cli_revive_set_pos.h"
#include "combat/damage.h"
#include "entity.h"

#include <cstdint>

class EntitySystem;

// Getting up again (Recv_cli_REVIVE_REQ and Recv_cli_SET_REVIVE_POS in the
// original server).
namespace Battle {

constexpr int32_t revive_scatter = 500;    // up to 5 m from the point on each axis
constexpr int32_t revive_hp_percent = 30;  // of full health

struct Place {
  uint16_t map;
  float x;
  float y;
};

// Where `entity` gets up for `type`:
// - the revive point: the map's revive point nearest to it (else the start);
// - the saved place: the one it saved, when on the same planet; else as the
//   revive point;
// - the start: the map's start point nearest to it (else a revive point);
// - where it is: there, unscattered.
// A point is scattered by `roll`; without any it stays where it is.
Place revive_place(const Registry& registry, Entity entity, RoseCommon::Packet::CliReviveReq::ReviveRequest type,
                   const Roll& roll);

// Where a login puts `entity` (not a map switch): where it was saved, as the
// original; one never placed (the table's default spot, 5200,5200 m) at its
// map's start, scattered by `roll`.
Place login_place(const Registry& registry, Entity entity, const Roll& roll);

// PAKCS_REVIVE_REQ. The dead pick a revive point, the saved place or the
// start; the living stay where they are. Both get up with 30 % of full
// health, the living with no more than they had.
void revive(EntitySystem& entitySystem, Entity entity, const RoseCommon::Packet::CliReviveReq& packet);

// ISC_REVIVE_PROTECTION from a map whose character revives onto this one:
// it is protected for what is left when it gets here. Never a client's.
void revived_elsewhere(EntitySystem&, Entity, const RoseCommon::Packet::IscReviveProtection&);
// A character arrived on this map: protected if revived onto it.
void arrived(Registry&, Entity);

// PAKCS_REVIVE_SET_POS: saves this map's revive point nearest to the
// character as its place.
void set_revive_point(EntitySystem& entitySystem, Entity entity, const RoseCommon::Packet::CliReviveSetPos& packet);

}  // namespace Battle
