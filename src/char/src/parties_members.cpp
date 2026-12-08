#include "parties.h"

#include "isc_party.h"
#include "srv_party_levelexp.h"
#include "srv_party_member.h"
#include "srv_party_reply.h"

#include <algorithm>
#include <numeric>

// Where members are (online, on which map, by which object id), what they
// are told of them, and the lookups the requests share.
namespace Parties {
using namespace RoseCommon::Packet;

void Core::enter(CharId who, Person person, bool login, Out& out) {
  person.online = true;
  people_[who] = std::move(person);
  const auto id = party_of(who);
  if (!id) return;
  auto& party = parties_.at(*id);
  if (login) {
    // Back: told it rejoined, the party's level, exp and the others.
    reply(who, SrvPartyReply::REJOIN, 0, out);
    tell_list(who, party, out);
  }
  tell_map(who, &party, out);
}

void Core::offline(CharId who, Out& out) {
  std::erase_if(invites_, [who](const auto& invite) { return invite.first == who || invite.second.first == who; });
  const auto id = party_of(who);
  if (!id) {
    people_.erase(who);
    return;
  }
  people_[who].online = false;
  auto& party = parties_.at(*id);
  if (party.members.front() != who) {
    for (const auto m : party.members) reply(m, SrvPartyReply::DISCONNECT, who, out);
    return;
  }
  // The leader gone: the next member online leads; with none, the party ends.
  if (!pass_lead(party)) return destroy(*id, out);
  const auto leader = object_id(party.members.front());
  for (const auto m : party.members) reply(m, SrvPartyReply::CHANGE_OWNER_AND_LEAVE, leader, out);
  tell_maps(party, out);
}

void Core::set_level(CharId who, uint16_t level, Out& out) {
  const auto it = people_.find(who);
  if (it == people_.end()) return;
  it->second.level = level;
  const auto id = party_of(who);
  if (!id) return;
  auto& party = parties_.at(*id);
  const auto rule = party.rule;
  apply_rule(party, rule, out);
  // Their maps share exp by the members' average level.
  if (party.rule == rule) tell_maps(party, out);
}

bool Core::pass_lead(Party& party) {
  const auto online = std::ranges::find_if(party.members, [this](CharId m) { return object_id(m) != 0; });
  if (online == party.members.end()) return false;
  // The rest keep their order.
  std::rotate(party.members.begin(), online, online + 1);
  return true;
}

void Core::forget_if_offline(CharId who) {
  if (const auto* p = person(who); p && !p->online && !party_of(who)) people_.erase(who);
}

SrvPartyMember::PartyMember Core::row(CharId who) const {
  SrvPartyMember::PartyMember row;
  const auto* p = person(who);
  row.set_tag(who).set_id(object_id(who)).set_name(p ? p->name : std::string{});
  return row;
}

void Core::tell_level(CharId who, const Party& party, bool up, Out& out) const {
  SrvPartyLevelexp::PartyExpData exp;
  exp.set_exp(party.exp).set_level_up(up ? 1 : 0);
  send(who, std::make_shared<SrvPartyLevelexp>(SrvPartyLevelexp::create(party.level, exp)), out);
}

void Core::tell_list(CharId who, const Party& party, Out& out) {
  tell_level(who, party, false, out);
  std::vector<SrvPartyMember::PartyMember> others;
  for (const auto m : party.members) {
    if (m != who) others.push_back(row(m));
  }
  auto list = SrvPartyMember::create(static_cast<SrvPartyMember::PartyRule>(party.rule),
                                     static_cast<SrvPartyMember::MemberCount>(others.size()));
  list.set_members(others);
  send(who, std::make_shared<SrvPartyMember>(std::move(list)), out);
}

void Core::tell_map(CharId who, const Party* party, Out& out) {
  std::vector<IscParty::Member> members;
  if (party) {
    for (const auto m : party->members) {
      IscParty::Member row;
      row.set_char_id(m).set_name(person(m) ? person(m)->name : std::string{});
      members.push_back(row);
    }
  }
  send(who,
       std::make_shared<IscParty>(party ? IscParty::create(party->id, party->members.front(), party->rule,
                                                           party->level, party->exp,
                                                           static_cast<uint16_t>(average_level(*party)), members)
                                        : IscParty::create(0, 0, 0, 0, 0, 0, {})),
       out);
}

void Core::tell_maps(const Party& party, Out& out) {
  for (const auto m : party.members) tell_map(m, &party, out);
}

void Core::reply(CharId to, uint8_t type, uint32_t source, Out& out) const {
  send(to,
       std::make_shared<SrvPartyReply>(SrvPartyReply::create(static_cast<SrvPartyReply::PartyReplyType>(type), source)),
       out);
}

// Only to whom is online: one gone gets the whole party when it is back.
void Core::send(CharId to, std::shared_ptr<RoseCommon::CRosePacket> packet, Out& out) const {
  if (const auto* p = person(to); p && p->online) out.push_back({to, std::move(packet)});
}

int Core::average_level(const Party& party) const {
  const int total = std::accumulate(party.members.begin(), party.members.end(), 0,
                                    [this](int sum, CharId m) { return sum + (person(m) ? person(m)->level : 0); });
  return total / static_cast<int>(std::max<size_t>(party.members.size(), 1));
}

std::optional<CharId> Core::on_map(uint16_t map, uint16_t object) const {
  for (const auto& [id, p] : people_) {
    if (p.online && p.map == map && p.object_id == object) return id;
  }
  return std::nullopt;
}

uint16_t Core::object_id(CharId who) const {
  const auto* p = person(who);
  return p && p->online ? p->object_id : 0;
}

Party* Core::led_by(CharId who) {
  const auto id = party_of(who);
  if (!id) return nullptr;
  auto& party = parties_.at(*id);
  return party.members.front() == who ? &party : nullptr;
}

std::optional<uint32_t> Core::party_of(CharId who) const {
  const auto it = party_of_.find(who);
  return it == party_of_.end() ? std::nullopt : std::optional<uint32_t>(it->second);
}

const Party* Core::party(uint32_t id) const {
  const auto it = parties_.find(id);
  return it == parties_.end() ? nullptr : &it->second;
}

const Person* Core::person(CharId who) const {
  const auto it = people_.find(who);
  return it == people_.end() ? nullptr : &it->second;
}

}  // namespace Parties
