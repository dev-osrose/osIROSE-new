#include "clan_packets.h"
#include "clans.h"
#include "srv_clan_chat.h"

#include <algorithm>
#include <cctype>

// The clan commands (GCMD_*): inviting and answering, leaving, kicks, ranks,
// handing over, disbanding, texts, the roster, chat.
namespace Clans {
using Result = RoseCommon::Packet::SrvClanCommand::ClanResult;

namespace {
bool same_name(const std::string& a, const std::string& b) {
  return std::ranges::equal(a, b, [](unsigned char x, unsigned char y) { return std::tolower(x) == std::tolower(y); });
}

const Member* named_in(const Clan& clan, const std::string& name) {
  const auto m = std::ranges::find_if(clan.members, [&](const Member& m) { return same_name(m.name, name); });
  return m == clan.members.end() ? nullptr : &*m;
}
}  // namespace

void Core::invite(CharId by, const std::string& name, Out& out) {
  if (rank_of(by).value_or(Rank::penalty) < Rank::sub_master) return;
  const auto& clan = *clan_of(by);
  const auto target = std::ranges::find_if(online_, [&](const auto& o) { return same_name(o.second.name, name); });
  if (target == online_.end()) return send(by, Packets::named(Result::JOIN_FAILED, name), out);
  if (target->second.clan) return send(by, Packets::named(Result::JOIN_HAS_CLAN, target->second.name), out);
  if (full(clan)) return send(by, Packets::result(Result::JOIN_FULL), out);
  invites_[target->first] = {by, clan.id};
  send(target->first, Packets::named(Result::INVITED, name_of(by)), out);
}

void Core::answer(CharId from, const std::string& inviter, bool yes, Out& out) {
  const auto invite = invites_.find(from);
  if (invite == invites_.end() || !same_name(name_of(invite->second.first), inviter)) return;
  const auto [by, clan_id] = invite->second;
  invites_.erase(invite);
  const auto name = name_of(from);
  if (!yes) return send(by, Packets::named(Result::REFUSED, name), out);
  const auto clan = clans_.find(clan_id);
  auto& me = online_.at(from);
  if (clan == clans_.end()) return;
  if (full(clan->second) || me.clan) return send(by, Packets::result(Result::JOIN_FULL), out);
  clan->second.members.push_back({from, name, Rank::junior, 0, me.level, me.job});
  me.clan = clan_id;
  out.effects.push_back({.kind = Effect::Kind::Join, .who = from, .clan = clan_id, .rank = Rank::junior});
  send(from, Packets::mine(Result::JOINED, clan->second, clan->second.members.back()), out);
  const auto inviter_name = name_of(by);
  tell_clan(clan_id, from, [&] {
    auto p = Packets::result(Result::JOIN_MEMBER);
    p->set_member(name).set_inviter(inviter_name);
    return p;
  }, out);
  // The client adds a joiner at level 0: its level and job after.
  tell_clan(clan_id, from, [&] {
    auto p = Packets::named(Result::MEMBER_JOB_LEVEL, name);
    p->set_level(me.level).set_job(me.job);
    return p;
  }, out);
  standings(clan_id, out);  // one more member
}

void Core::quit(CharId who, Out& out) {
  auto* clan = clan_of(who);
  if (!clan || rank_of(who) == Rank::master) return;
  const auto name = name_of(who);
  tell_clan(clan->id, std::nullopt, [&] { return Packets::named(Result::QUIT, name); }, out);
  drop_member(*clan, who, out);
}

void Core::kick(CharId by, const std::string& name, Out& out) {
  const auto by_rank = rank_of(by).value_or(Rank::penalty);
  if (by_rank < Rank::sub_master) return;
  auto& clan = *clan_of(by);
  const auto* target = named_in(clan, name);
  // Only someone of a lower rank (the original let a sub-master kick the
  // master).
  if (!target || target->id == by || target->rank >= by_rank) return;
  const auto [id, member, kicker] = std::tuple{target->id, target->name, name_of(by)};
  tell_clan(clan.id, std::nullopt, [&] {
    auto p = Packets::result(Result::KICK);
    p->set_member(member).set_kicker(kicker);
    return p;
  }, out);
  drop_member(clan, id, out);
}

void Core::step_rank(CharId by, const std::string& name, bool up, Out& out) {
  if (rank_of(by) != Rank::master) return;
  auto& clan = *clan_of(by);
  const auto* target = named_in(clan, name);
  if (!target || target->id == by) return;
  uint8_t rank = target->rank;
  if (up) {
    // Up to sub-master; the master is handed over, not promoted to.
    if (rank >= Rank::sub_master) return;
    ++rank;
    const auto have = std::ranges::count(clan.members, rank, &Member::rank);
    if (static_cast<size_t>(have) >= rank_cap(rank, clan.level)) return;
  } else {
    if (rank == Rank::penalty) return;
    --rank;
  }
  change_rank(clan, target->id, rank, name_of(by), out);
}

void Core::hand_over(CharId by, const std::string& name, Out& out) {
  if (rank_of(by) != Rank::master) return;
  auto& clan = *clan_of(by);
  const auto* target = named_in(clan, name);
  if (!target || target->id == by || target->rank < Rank::commander) return;
  const auto master = name_of(by);
  change_rank(clan, target->id, Rank::master, master, out);
  change_rank(clan, by, Rank::commander, master, out);
}

void Core::disband(CharId by, Out& out) {
  const auto* clan = clan_of(by);
  if (!clan || rank_of(by) != Rank::master || clan->members.size() != 1) return;
  dissolve(clan->id, out);
}

void Core::set_slogan(CharId by, const std::string& text, Out& out) {
  if (rank_of(by) != Rank::master) return;
  auto& clan = *clan_of(by);
  clan.slogan = slogan(text);
  out.effects.push_back({.kind = Effect::Kind::Texts, .clan = clan.id, .slogan = clan.slogan});
  tell_clan(clan.id, std::nullopt, [&] { return Packets::named(Result::SLOGAN, clan.slogan); }, out);
}

void Core::set_notice(CharId by, const std::string& text, Out& out) {
  if (rank_of(by) != Rank::master) return;
  auto& clan = *clan_of(by);
  clan.notice = notice(text);
  out.effects.push_back({.kind = Effect::Kind::Texts, .clan = clan.id, .notice = clan.notice});
  tell_clan(clan.id, std::nullopt, [&] { return Packets::named(Result::MOTD, clan.notice); }, out);
}

void Core::roster(CharId who, Out& out) const {
  const auto* clan = clan_of(who);
  if (!clan) return;
  std::vector<RoseCommon::Packet::SrvClanCommand::ClanMember> rows;
  for (const auto& m : clan->members) rows.push_back(Packets::row(m, online_.contains(m.id)));
  auto p = Packets::result(Result::ROSTER);
  p->set_members(rows);
  send(who, p, out);
}

void Core::info(CharId who, Out& out) const {
  const auto* clan = clan_of(who);
  const auto* m = clan ? member(*clan, who) : nullptr;
  if (m) send(who, Packets::mine(Result::DATA, *clan, *m), out);
}

void Core::chat(CharId by, const std::string& text, Out& out) const {
  const auto* clan = clan_of(by);
  if (!clan) return;
  const auto from = name_of(by);
  tell_clan(clan->id, std::nullopt, [&] {
    return std::make_shared<RoseCommon::Packet::SrvClanChat>(RoseCommon::Packet::SrvClanChat::create(from, text));
  }, out);
}

void Core::change_rank(Clan& clan, CharId who, uint8_t rank, const std::string& by, Out& out) {
  auto* m = member(clan, who);
  if (!m) return;
  m->rank = rank;
  out.effects.push_back({.kind = Effect::Kind::SetRank, .who = who, .clan = clan.id, .rank = rank});
  const auto row = Packets::row(*m, online_.contains(who));
  tell_clan(clan.id, std::nullopt, [&] {
    auto p = Packets::result(Result::MEMBER_POSITION);
    p->set_row(row);
    return p;
  }, out);
  if (!online_.contains(who)) return;
  auto told = Packets::result(Result::POSITION);
  told->set_by(by).set_rank(static_cast<RoseCommon::Packet::SrvClanCommand::ClanRank>(rank));
  send(who, told, out);
  show(who, out);
}

void Core::drop_member(Clan& clan, CharId who, Out& out) {
  std::erase_if(clan.members, [who](const Member& m) { return m.id == who; });
  out.effects.push_back({.kind = Effect::Kind::Leave, .who = who, .clan = clan.id});
  if (const auto me = online_.find(who); me != online_.end()) {
    me->second.clan.reset();
    show(who, out);
  }
  standings(clan.id, out);  // one fewer
}

void Core::dissolve(ClanId clan, Out& out) {
  out.effects.push_back({.kind = Effect::Kind::Disband, .clan = clan});
  const auto members = online_members(clan);
  clans_.erase(clan);
  std::erase_if(invites_, [clan](const auto& invite) { return invite.second.second == clan; });
  for (const auto id : members) {
    send(id, Packets::result(Result::DESTROYED), out);
    online_.at(id).clan.reset();
    show(id, out);
  }
}

}  // namespace Clans
