#pragma once

#include "cli_party_chat.h"
#include "cli_party_req.h"
#include "entity.h"
#include "isc_party.h"
#include "isc_party_warp.h"
#include "srv_party_member_update.h"

class EntitySystem;

namespace Party {

// A party request, on to the character server; an invite (create, join)
// only to someone in view and alive, else answered here.
void request(EntitySystem& entitySystem, Entity entity, const RoseCommon::Packet::CliPartyReq& packet);

// Party chat, on to the character server unless the player is muted.
void chat(EntitySystem& entitySystem, Entity entity, const RoseCommon::Packet::CliPartyChat& packet);

// The character server's party for a member (none when 0), kept on it;
// the other members told of it when it is new to the map or the party; a
// new party level fills it up when alive.
void isc_party(EntitySystem& entitySystem, Entity entity, const RoseCommon::Packet::IscParty& packet);

// The party's warp (CParty::Warp_USERS) for the members besides `entity`:
// those on this map go, the others are sent ISC_PARTY_WARP by name.
void warp_others(EntitySystem& entitySystem, Entity entity, uint16_t map, float x, float y);
// ISC_PARTY_WARP: the member goes where its party's warp takes it.
void warp(EntitySystem& entitySystem, Entity entity, const RoseCommon::Packet::IscPartyWarp& packet);

// A member went up (or down) a level: the others shown it, the character
// server told (its party's rules see levels).
void level_changed(EntitySystem& entitySystem, Entity entity);

// The other members of its party shown it (PAKWC_PARTY_MEMBER_UPDATE).
void tell_others(Registry& registry, Entity entity);

// A member as the party list shows it (tag_PARTY_MEMBER).
RoseCommon::Packet::SrvPartyMemberUpdate::PartyMember row(const Registry& registry, Entity entity);

}  // namespace Party
