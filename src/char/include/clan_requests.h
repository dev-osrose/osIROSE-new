#pragma once

#include "cli_clan_chat.h"
#include "cli_clan_command.h"
#include "cli_clan_icon_req.h"
#include "cli_clan_icon_set.h"
#include "cli_clan_icon_timestamp.h"
#include "isc_clan_adjust.h"

class CCharServer;
class User;

namespace Char {
// PAKCS_CLAN_COMMAND: from the world server connection, or GCMD_CREATE
// passed on by the map once it took the fee.
void clan_command(const RoseCommon::Packet::CliClanCommand& packet, CCharServer& server, User& user);
void clan_chat(const RoseCommon::Packet::CliClanChat& packet, CCharServer& server, User& user);
// Marks: the master's upload, a clan's mark asked for, when it was uploaded.
void clan_mark_set(const RoseCommon::Packet::CliClanIconSet& packet, CCharServer& server, User& user);
void clan_mark_req(const RoseCommon::Packet::CliClanIconReq& packet, CCharServer& server, User& user);
void clan_mark_time(const RoseCommon::Packet::CliClanIconTimestamp& packet, CCharServer& server, User& user);
// ISC_CLAN_ADJUST: a quest's change to the member's clan, from its map.
void clan_adjust(const RoseCommon::Packet::IscClanAdjust& packet, CCharServer& server, User& user);
// On a map, or a new level: the clan core knows the member's level and job.
void clan_member(CCharServer& server, const User& user);
}  // namespace Char
