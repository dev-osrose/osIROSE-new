#pragma once

#include "entity.h"
#include "srv_global_flags.h"

#include <cstdint>

class EntitySystem;

// The map's PK flag (ZONE_FLAG_PK_ALLOWED): with it on, players fight
// players by their teams. On from the start where zone_data.json's PvpState
// is 1 or 2; AI action 32 changes it. Players on the map are told of a
// change (GSV_SET_GLOBAL_FLAG) and of the flag when they join.
namespace Pk {
constexpr uint32_t pk_allowed = 1;  // ZONE_FLAG_PK_ALLOWED, in the global flags

// Whether a zone's PvpState has PK on from the start.
constexpr bool from_start(uint8_t pvp_state) { return pvp_state == 1 || pvp_state == 2; }

// The flag of the map an EntitySystem runs (in its registry's context).
struct Flag {
  uint16_t map = 0;
  bool on = false;
};

// Sets the flag of `map` as its zone starts it.
void start(Registry& registry, uint16_t map);
// Whether PK is on on this map (off without a flag).
bool on(const Registry& registry);
// The map's global flags as the client is told them.
uint32_t flags(const Registry& registry);
// Turns PK on or off on `map`; its players are told of a change
// (SrvGlobalFlags). Another map is sent the flags it is to have, through
// the character server.
void set(Registry& registry, uint16_t map, bool on);
// SrvGlobalFlags from another map's set: this map's flag. Never a client's.
void told(EntitySystem&, Entity, const RoseCommon::Packet::SrvGlobalFlags&);
}  // namespace Pk
