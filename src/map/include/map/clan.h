#pragma once

#include "cli_clan_command.h"
#include "entity_system.h"
#include "isc_clan.h"
#include "srv_player_char.h"

// A map's side of clans: founding one (its level and fee here, the rest on
// the character server), the clan the character server says a player is
// in, kept and shown around it.
namespace Clan {
// PAKCS_CLAN_COMMAND on the map: only GCMD_CREATE (the rest go to the
// world server); the fee taken and the request passed on, or refused.
void command(EntitySystem& es, Entity entity, const RoseCommon::Packet::CliClanCommand& packet);
// ISC_CLAN: the player's clan now, and a founding fee to give back.
void isc_clan(EntitySystem& es, Entity entity, const RoseCommon::Packet::IscClan& packet);
// The player packets' clan tail: one entry when in a clan.
std::vector<RoseCommon::Packet::SrvPlayerChar::ClanTag> tag(const Registry& registry, Entity entity);
}  // namespace Clan
