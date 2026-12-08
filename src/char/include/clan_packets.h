#pragma once

#include "clans.h"
#include "isc_clan.h"
#include "isc_clan_adjust.h"
#include "srv_clan_command.h"

// The clan packets the core sends (tag_MY_CLAN, tag_CLAN_MEMBER).
namespace Clans::Packets {
using RoseCommon::Packet::SrvClanCommand;

std::shared_ptr<SrvClanCommand> result(SrvClanCommand::ClanResult result);
// CREATED, JOINED, DATA: the clan as `member` sees it, with its texts;
// INFO: without them.
std::shared_ptr<SrvClanCommand> mine(SrvClanCommand::ClanResult result, const Clan& clan, const Member& member);
SrvClanCommand::ClanMember row(const Member& member, bool online);
// A result naming someone (JOIN_FAILED, JOIN_HAS_CLAN, INVITED, REFUSED...).
std::shared_ptr<SrvClanCommand> named(SrvClanCommand::ClanResult result, const std::string& name);
// ISC_CLAN_ADJUST: a quest's change, as the core takes it.
Change change(const RoseCommon::Packet::IscClanAdjust& packet);
// ISC_CLAN: the member's clan for its map.
RoseCommon::Packet::IscClan shown(const Shown& shown);
// A clan's mark (PAKCC_CLAN_ICON_REPLY), or an upload refused.
std::shared_ptr<RoseCommon::CRosePacket> mark(ClanId clan, uint16_t crc, const std::vector<uint8_t>& data);
std::shared_ptr<RoseCommon::CRosePacket> mark_refused(Marking why);
// When a mark was uploaded, in UTC; all 0 when never.
std::shared_ptr<RoseCommon::CRosePacket> mark_time(std::optional<int64_t> at);

}  // namespace Clans::Packets
