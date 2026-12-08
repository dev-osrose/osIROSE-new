#pragma once

#include "cli_party_chat.h"
#include "cli_party_reply.h"
#include "cli_party_req.h"
#include "cli_party_rule.h"
#include "isc_party_event.h"

class CCharServer;
class User;

// The party requests the maps pass on (the player's), and what maps tell of
// a member: on to the parties (parties.h), what they say sent on.
namespace Char {
void party_request(const RoseCommon::Packet::CliPartyReq& packet, CCharServer& server, User& user);
void party_reply(const RoseCommon::Packet::CliPartyReply& packet, CCharServer& server, User& user);
void party_rule(const RoseCommon::Packet::CliPartyRule& packet, CCharServer& server, User& user);
void party_chat(const RoseCommon::Packet::CliPartyChat& packet, CCharServer& server, User& user);
void party_event(const RoseCommon::Packet::IscPartyEvent& packet, CCharServer& server, User& user);
}  // namespace Char
