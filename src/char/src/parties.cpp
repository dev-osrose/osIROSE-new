#include "parties.h"

#include "cli_party_reply.h"
#include "cli_party_req.h"
#include "isc_party.h"
#include "srv_party_chat.h"
#include "srv_party_levelexp.h"
#include "srv_party_member.h"
#include "srv_party_reply.h"
#include "srv_party_req.h"
#include "srv_party_rule.h"

#include <algorithm>
#include <numeric>

namespace Parties {
using namespace RoseCommon::Packet;

bool level_ok(int level, int average, int party_level) {
  const int low = static_cast<int>(average * 0.92f) - 6;
  const int high = static_cast<int>(average * 1.08f + 6.f + party_level / 6.f);
  return level >= low && level <= high;
}

uint8_t enforce_rule(uint8_t rule, const std::vector<int>& levels) {
  if (levels.empty()) return rule;
  const auto [low, high] = std::ranges::minmax(levels);
  return high - low >= 10 ? static_cast<uint8_t>(rule | exp_per_player) : rule;
}

uint32_t need_exp(uint8_t level) { return (level + 7u) * (level + 10u) * 5u + 200u; }

uint32_t waned_exp(uint8_t level, size_t members, Clock::duration elapsed) {
  const auto ms = std::max<int64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(elapsed).count(), 0);
  return static_cast<uint32_t>(std::min<int64_t>((level / 2 + static_cast<int64_t>(members)) * ms / 10'000, UINT32_MAX));
}

uint32_t kill_exp(int diff, int a, int b) {
  if (diff < 0) return 0;
  return static_cast<uint32_t>(std::max<int64_t>(int64_t{diff + a} * (diff + a + 1) * b / 10 + 2, 0));
}

void Core::request(CharId from, uint8_t type, uint32_t target, Out& out) {
  switch (type) {
    case CliPartyReq::CREATE:
    case CliPartyReq::JOIN: invite(from, target, type == CliPartyReq::JOIN, out); return;
    case CliPartyReq::LEAVE: leave(from, out); return;
    case CliPartyReq::BAN: kick(from, target, out); return;
    case CliPartyReq::CHANGE_OWNER: {
      // The new leader by its object id: a member online, on this map first.
      const auto* party = led_by(from);
      if (!party) return;
      const auto* me = person(from);
      std::optional<CharId> to;
      for (const auto m : party->members) {
        const auto* p = person(m);
        if (m == from || !p || !p->online || p->object_id != target) continue;
        if (!to || p->map == me->map) to = m;
      }
      if (to) lead(from, *to, out);
      return;
    }
    default: return;
  }
}

void Core::invite(CharId from, uint32_t object, bool join, Out& out) {
  const auto* me = person(from);
  if (!me) return;
  const auto mine = party_of(from);
  if (join ? !led_by(from) : mine.has_value()) return;
  const auto refuse = [&](SrvPartyReply::PartyReplyType type) { reply(from, type, object, out); };
  const auto to = on_map(me->map, static_cast<uint16_t>(object));
  if (!to || *to == from) return refuse(SrvPartyReply::NOT_FOUND);
  if (party_of(*to)) return refuse(SrvPartyReply::BUSY);
  const int average = mine ? average_level(parties_.at(*mine)) : me->level;
  const int party_level = mine ? parties_.at(*mine).level : 0;
  if (!level_ok(person(*to)->level, average, party_level)) return refuse(SrvPartyReply::INVALID_LEVEL);
  invites_[*to] = {from, join};
  send(*to,
       std::make_shared<SrvPartyReq>(
           SrvPartyReq::create(join ? SrvPartyReq::JOIN : SrvPartyReq::CREATE, me->object_id, me->name)),
       out);
}

void Core::reply(CharId from, uint8_t type, uint32_t inviter_object, Clock::time_point now, Out& out) {
  const auto invite = invites_.find(from);
  if (invite == invites_.end()) return;
  const auto inviter = invite->second.first;
  const auto* by = person(inviter);
  if (!by || !by->online || by->object_id != inviter_object) return;
  invites_.erase(invite);
  if (type == CliPartyReply::ACCEPT_CREATE || type == CliPartyReply::ACCEPT_JOIN) return accept(from, inviter, now, out);
  // A refusal, or the client's own BUSY, back to the inviter.
  reply(inviter, type, object_id(from), out);
}

void Core::accept(CharId joiner, CharId inviter, Clock::time_point now, Out& out) {
  if (party_of(joiner)) return;
  auto id = party_of(inviter);
  if (id && parties_.at(*id).members.front() != inviter) {
    return reply(joiner, SrvPartyReply::DESTROY, object_id(inviter), out);
  }
  if (!id) {
    id = ++next_;
    parties_[*id] = Party{.id = *id, .members = {inviter}, .last_kill = now};
    party_of_[inviter] = *id;
  }
  auto& party = parties_.at(*id);
  if (party.members.size() >= max_members) return reply(joiner, SrvPartyReply::FULL, object_id(inviter), out);
  reply(inviter, SrvPartyReply::ACCEPT_CREATE, object_id(joiner), out);
  // The joiner: the party's level and exp, and the others; they, the joiner.
  tell_list(joiner, party, out);
  for (const auto m : party.members) {
    auto added = SrvPartyMember::create(static_cast<SrvPartyMember::PartyRule>(party.rule), SrvPartyMember::ONE);
    added.set_members({row(joiner)});
    send(m, std::make_shared<SrvPartyMember>(std::move(added)), out);
  }

  party.members.push_back(joiner);
  party_of_[joiner] = *id;
  apply_rule(party, party.rule, out);
  tell_maps(party, out);
}

void Core::leave(CharId who, Out& out) {
  invites_.erase(who);
  const auto id = party_of(who);
  if (!id) return;
  auto& party = parties_.at(*id);
  std::erase(party.members, who);
  party_of_.erase(who);
  tell_map(who, nullptr, out);
  forget_if_offline(who);
  if (party.members.size() <= 1) return destroy(*id, out);
  // The leader gone: the next member online leads, or the next at all.
  if (!pass_lead(party)) return destroy(*id, out);
  for (const auto m : party.members) {
    auto left = SrvPartyMember::create(static_cast<SrvPartyMember::PartyRule>(party.rule), SrvPartyMember::REMOVE);
    left.set_tag(who).set_leader(party.members.front());
    send(m, std::make_shared<SrvPartyMember>(std::move(left)), out);
  }
  tell_maps(party, out);
}

void Core::kick(CharId by, CharId tag, Out& out) {
  const auto* party = led_by(by);
  if (!party || tag == by || std::ranges::find(party->members, tag) == party->members.end()) return;
  reply(tag, SrvPartyReply::BAN, tag, out);
  leave(tag, out);
}

void Core::lead(CharId by, CharId to, Out& out) {
  auto& party = *led_by(by);
  std::iter_swap(party.members.begin(), std::ranges::find(party.members, to));
  for (const auto m : party.members) reply(m, SrvPartyReply::CHANGE_OWNER, object_id(to), out);
  tell_maps(party, out);
}

void Core::set_rule(CharId by, uint8_t rule, Out& out) {
  if (auto* party = led_by(by)) apply_rule(*party, rule, out);
}

void Core::apply_rule(Party& party, uint8_t wanted, Out& out) {
  std::vector<int> levels;
  for (const auto m : party.members) levels.push_back(person(m) ? person(m)->level : 0);
  const auto rule = enforce_rule(wanted, levels);
  if (rule == party.rule) return;
  party.rule = rule;
  for (const auto m : party.members) {
    send(m, std::make_shared<SrvPartyRule>(SrvPartyRule::create(static_cast<SrvPartyRule::PartyRule>(rule))), out);
  }
  tell_maps(party, out);
}

void Core::chat(CharId by, const std::string& text, Out& out) {
  const auto id = party_of(by);
  if (!id) return;
  for (const auto m : parties_.at(*id).members) {
    send(m, std::make_shared<SrvPartyChat>(SrvPartyChat::create(object_id(by), text)), out);
  }
}

void Core::destroy(uint32_t id, Out& out) {
  const auto members = parties_.at(id).members;
  parties_.erase(id);
  for (const auto m : members) {
    party_of_.erase(m);
    reply(m, SrvPartyReply::DESTROY, 0, out);
    tell_map(m, nullptr, out);
    forget_if_offline(m);
  }
}

}  // namespace Parties
