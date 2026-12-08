#include "clans.h"

#include "clan_packets.h"

#include <algorithm>
#include <cctype>

namespace Clans {
using Result = RoseCommon::Packet::SrvClanCommand::ClanResult;

namespace {
// `text` without control characters (`keep` kept), cut to `chars` UTF-8
// characters.
std::string clean(const std::string& text, size_t chars, char keep) {
  std::string kept;
  size_t count = 0;
  for (const char c : text) {
    const auto byte = static_cast<unsigned char>(c);
    if ((byte < 0x20 || byte == 0x7F) && c != keep) continue;
    const bool starts = (byte & 0xC0) != 0x80;
    if (starts && count++ == chars) break;
    kept += c;
  }
  return kept;
}

size_t utf8_chars(const std::string& text) {
  return std::ranges::count_if(text, [](char c) { return (static_cast<unsigned char>(c) & 0xC0) != 0x80; });
}
}  // namespace

size_t rank_cap(uint8_t rank, uint8_t level) {
  switch (rank) {
    case Rank::veteran: return static_cast<size_t>(level * 1.8f) + 2;
    case Rank::commander: return level + 2u;
    case Rank::sub_master: return static_cast<size_t>(level * 0.3f) + 1;
    case Rank::master: return 1;
    default: return SIZE_MAX;
  }
}

bool valid_name(const std::string& name) {
  const auto chars = utf8_chars(name);
  return chars >= 2 && chars <= 20 &&
         std::ranges::none_of(name, [](char c) { return static_cast<unsigned char>(c) <= 0x20 || c == 0x7F; });
}

std::string slogan(const std::string& text) { return clean(text, slogan_chars, '\0'); }
std::string notice(const std::string& text) { return clean(text, notice_chars, '\n'); }

void Core::online(CharId who, const std::string& name, int16_t level, int16_t job, Out& out) {
  if (const auto known = online_.find(who); known != online_.end()) {
    auto& o = known->second;
    if (o.level == level && o.job == job) return;
    o.level = level;
    o.job = job;
    auto* clan = clan_of(who);
    if (!clan) return;
    if (auto* m = member(*clan, who)) {
      m->level = level;
      m->job = job;
    }
    tell_clan(clan->id, std::nullopt, [&] {
      auto p = Packets::named(Result::MEMBER_JOB_LEVEL, name);
      p->set_level(level).set_job(job);
      return p;
    }, out);
    return;
  }
  online_[who] = Online{name, level, job, std::nullopt};
  out.effects.push_back({.kind = Effect::Kind::Load, .who = who});
}

void Core::loaded(CharId who, std::optional<Clan> loaded, Out& out) {
  const auto me = online_.find(who);
  if (me == online_.end() || !loaded) return;  // gone again, or in no clan
  // A clan already here is newer than the database's.
  auto& clan = clans_.try_emplace(loaded->id, std::move(*loaded)).first->second;
  auto* m = member(clan, who);
  if (!m) return;
  m->level = me->second.level;
  m->job = me->second.job;
  me->second.clan = clan.id;
  send(who, Packets::mine(Result::DATA, clan, *m), out);
  const auto row = Packets::row(*m, true);
  tell_clan(clan.id, who, [&] {
    auto p = Packets::result(Result::MEMBER_LOGIN);
    p->set_row(row);
    return p;
  }, out);
  show(who, out);
}

void Core::offline(CharId who, Out& out) {
  const auto me = online_.find(who);
  if (me == online_.end()) return;
  const auto clan_id = me->second.clan;
  online_.erase(me);
  invites_.erase(who);
  std::erase_if(invites_, [who](const auto& invite) { return invite.second.first == who; });
  founding_.erase(who);
  if (!clan_id) return;
  auto& clan = clans_.at(*clan_id);
  if (const auto* m = member(clan, who)) {
    const auto row = Packets::row(*m, false);
    tell_clan(clan.id, std::nullopt, [&] {
      auto p = Packets::result(Result::MEMBER_LOGOUT);
      p->set_row(row);
      return p;
    }, out);
  }
  // Kept while one of its members is on.
  if (online_members(clan.id).empty()) clans_.erase(clan.id);
}

void Core::create(CharId who, const std::string& name, const std::string& text, uint16_t back, uint16_t center,
                  Out& out) {
  const auto me = online_.find(who);
  if (me == online_.end()) return;
  const auto kept = Clans::slogan(text);
  if (me->second.clan || founding_.contains(who) || !valid_name(name) || kept.empty()) {
    out.shown.push_back({.who = who, .tag = std::nullopt, .refund = true});
    return send(who, Packets::result(Result::CREATE_FAILED), out);
  }
  founding_.insert(who);
  out.effects.push_back({.kind = Effect::Kind::Found, .who = who, .name = name, .slogan = kept,
                         .mark_back = back, .mark_center = center});
}

void Core::founded(CharId who, std::optional<Clan> clan, Out& out) {
  if (!founding_.erase(who) || !online_.contains(who)) return;
  if (!clan) {
    out.shown.push_back({.who = who, .tag = std::nullopt, .refund = true});
    return send(who, Packets::result(Result::DUPLICATE_NAME), out);
  }
  const auto id = clan->id;
  auto& kept = clans_[id] = std::move(*clan);
  online_.at(who).clan = id;
  if (const auto* m = member(kept, who)) send(who, Packets::mine(Result::CREATED, kept, *m), out);
  show(who, out);
}

const Clan* Core::clan_of(CharId who) const {
  const auto me = online_.find(who);
  if (me == online_.end() || !me->second.clan) return nullptr;
  const auto clan = clans_.find(*me->second.clan);
  return clan == clans_.end() ? nullptr : &clan->second;
}

Clan* Core::clan_of(CharId who) { return const_cast<Clan*>(std::as_const(*this).clan_of(who)); }

Member* Core::member(Clan& clan, CharId who) {
  const auto m = std::ranges::find(clan.members, who, &Member::id);
  return m == clan.members.end() ? nullptr : &*m;
}

const Member* Core::member(const Clan& clan, CharId who) const {
  const auto m = std::ranges::find(clan.members, who, &Member::id);
  return m == clan.members.end() ? nullptr : &*m;
}

std::optional<uint8_t> Core::rank_of(CharId who) const {
  const auto* clan = clan_of(who);
  const auto* m = clan ? member(*clan, who) : nullptr;
  return m ? std::optional{m->rank} : std::nullopt;
}

std::string Core::name_of(CharId who) const {
  const auto me = online_.find(who);
  return me == online_.end() ? std::string{} : me->second.name;
}

bool Core::full(const Clan& clan) const {
  return clan.members.size() >= max_members[std::clamp<size_t>(clan.level, 1, max_members.size()) - 1];
}

void Core::send(CharId to, std::shared_ptr<RoseCommon::CRosePacket> packet, Out& out) const {
  if (online_.contains(to)) out.sends.push_back({to, std::move(packet)});
}

void Core::tell_clan(ClanId clan, std::optional<CharId> but,
                     const std::function<std::shared_ptr<RoseCommon::CRosePacket>()>& make, Out& out) const {
  for (const auto id : online_members(clan)) {
    if (id != but) send(id, make(), out);
  }
}

void Core::show(CharId who, Out& out) const {
  const auto* clan = clan_of(who);
  const auto* m = clan ? member(*clan, who) : nullptr;
  if (!m) return out.shown.push_back({.who = who});
  out.shown.push_back({.who = who,
                       .tag = Tag{clan->id, clan->mark_back, clan->mark_center, clan->level, m->rank, clan->name,
                                  clan->score, clan->money, static_cast<int16_t>(clan->members.size()),
                                  m->contribution, clan->skills}});
}

std::vector<CharId> Core::online_members(ClanId clan) const {
  std::vector<CharId> ids;
  for (const auto& [id, o] : online_) {
    if (o.clan == clan) ids.push_back(id);
  }
  std::ranges::sort(ids);
  return ids;
}

}  // namespace Clans
