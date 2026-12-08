#include "party_requests.h"

#include "ccharserver.h"
#include "clan_requests.h"
#include "user.h"

namespace Char {
namespace {
template <class F>
void with_parties(CCharServer& server, F&& f) {
  Parties::Out out;
  f(server.parties(), out);
  server.send(out);
}
}  // namespace

void party_request(const RoseCommon::Packet::CliPartyReq& packet, CCharServer& server, User& user) {
  with_parties(server, [&](auto& parties, auto& out) {
    parties.request(user.get_charId(), packet.get_type(), packet.get_target(), out);
  });
}

void party_reply(const RoseCommon::Packet::CliPartyReply& packet, CCharServer& server, User& user) {
  with_parties(server, [&](auto& parties, auto& out) {
    parties.reply(user.get_charId(), packet.get_type(), packet.get_target(), Parties::Clock::now(), out);
  });
}

void party_rule(const RoseCommon::Packet::CliPartyRule& packet, CCharServer& server, User& user) {
  with_parties(server, [&](auto& parties, auto& out) { parties.set_rule(user.get_charId(), packet.get_rule(), out); });
}

void party_chat(const RoseCommon::Packet::CliPartyChat& packet, CCharServer& server, User& user) {
  with_parties(server, [&](auto& parties, auto& out) { parties.chat(user.get_charId(), packet.get_message(), out); });
}

void party_event(const RoseCommon::Packet::IscPartyEvent& packet, CCharServer& server, User& user) {
  using RoseCommon::Packet::IscPartyEvent;
  with_parties(server, [&](auto& parties, auto& out) {
    if (packet.get_kind() == IscPartyEvent::LEVEL) {
      user.set_level(packet.get_level());
      parties.set_level(user.get_charId(), packet.get_level(), out);
    } else {
      parties.kill(user.get_charId(), packet.get_level(), packet.get_a(), packet.get_b(), Parties::Clock::now(), out);
    }
  });
  // A new level: the clan's roster too.
  if (packet.get_kind() == IscPartyEvent::LEVEL) clan_member(server, user);
}
}  // namespace Char
