#include "clan_mark.h"
#include "clan_packets.h"
#include "clans.h"

#include <algorithm>

// Marks: the master's upload, asking for a clan's mark, and when it was
// uploaded. The marks stay in the database.
namespace Clans {

void Core::set_mark(CharId by, std::vector<uint8_t> upload, Out& out) {
  // Only the master, as the original; what the client cannot send dropped.
  if (upload.empty() || upload.size() > ClanMark::upload_max || rank_of(by) != Rank::master) return;
  // Only a mark goes to everyone's image decoders, with the CRC of what it holds.
  const auto crc = ClanMark::checked(upload);
  const auto* clan = clan_of(by);
  if (!crc || !clan) return;
  out.effects.push_back(
      {.kind = Effect::Kind::Mark, .who = by, .clan = clan->id, .mark_center = *crc, .data = std::move(upload)});
}

void Core::marked(const Effect& mark, Marking result, int64_t at, Out& out) {
  if (result != Marking::Set) return send(mark.who, Packets::mark_refused(result), out);
  const auto found = clans_.find(mark.clan);
  if (found == clans_.end()) return;  // nobody of it online any more
  auto& clan = found->second;
  clan.mark_back = 0;
  clan.mark_center = mark.mark_center;
  clan.mark_at = at;
  // The replies first: the client compares the center it had with the new
  // CRC when one comes, to say it is registered.
  tell_clan(clan.id, std::nullopt, [&] { return Packets::mark(clan.id, mark.mark_center, mark.data); }, out);
  for (const auto member : online_members(clan.id)) show(member, out);
}

void Core::ask_mark(CharId who, ClanId clan, Clock::time_point now, Out& out) {
  const auto found = online_.find(who);
  if (found == online_.end()) return;
  auto& o = found->second;
  const auto seconds = std::chrono::duration<double>(now - o.asked).count();
  o.mark_asks = std::min(o.mark_asks + std::max(seconds, 0.0) * mark_asks_per_second, mark_asks_at_once);
  o.asked = now;
  if (o.mark_asks < 1) return;
  o.mark_asks -= 1;
  out.effects.push_back({.kind = Effect::Kind::MarkFor, .who = who, .clan = clan});
}

void Core::mark_found(CharId who, ClanId clan, const std::optional<std::vector<uint8_t>>& mark, Out& out) {
  // None uploaded, or one kept that is no mark: nothing (an id-0 answer
  // opens an error box).
  if (!mark || !online_.contains(who)) return;
  if (const auto crc = ClanMark::checked(*mark)) send(who, Packets::mark(clan, *crc, *mark), out);
}

void Core::mark_time(CharId who, Out& out) const {
  if (const auto* clan = clan_of(who)) send(who, Packets::mark_time(clan->mark_at), out);
}

}  // namespace Clans
