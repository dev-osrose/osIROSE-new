#include "clan_packets.h"
#include "clans.h"

#include <algorithm>
#include <limits>
#include <optional>
#include <tuple>

// A clan's level, score, money and skills and its members' contributions:
// changed by quests on the maps, saved, told to the members' clients
// (INFO) and maps (the clan shown).
namespace Clans {

namespace {
using Int64 = std::numeric_limits<int64_t>;

// a + b and a - b, or nothing where the result leaves int64_t.
std::optional<int64_t> plus(int64_t a, int64_t b) {
  if (b > 0 ? a > Int64::max() - b : a < Int64::min() - b) return std::nullopt;
  return a + b;
}

std::optional<int64_t> minus(int64_t a, int64_t b) {
  if (b < 0 ? a > Int64::max() + b : a < Int64::min() + b) return std::nullopt;
  return a - b;
}

// `value` set to, added or less `n`, kept within its type
// (saturating arithmetic).
template <class T>
T applied(T value, Op op, int64_t n) {
  using Limits = std::numeric_limits<T>;
  const std::optional<int64_t> result = op == Op::Add   ? plus(int64_t{value}, n)
                                        : op == Op::Sub ? minus(int64_t{value}, n)
                                                        : n;
  if (!result) return (op == Op::Add) == (n > 0) ? Limits::max() : Limits::min();
  return static_cast<T>(std::clamp<int64_t>(*result, Limits::min(), Limits::max()));
}
}  // namespace

void Core::adjust(CharId who, uint32_t at, const Change& change, Out& out) {
  auto* clan = clan_of(who);
  if (!clan) return;
  using Kind = Change::Kind;
  // The money is the master's to change (as the original).
  if (change.kind == Kind::Money && rank_of(who) != Rank::master) return;
  if (change.kind == Kind::Contribution) {
    auto* m = member(*clan, who);
    m->contribution = applied(m->contribution, change.op, change.value);
    out.effects.push_back({.kind = Effect::Kind::Contribution, .who = who, .clan = clan->id,
                           .contribution = m->contribution});
    return inform(clan->id, out);
  }
  const auto before = std::tuple{clan->level, clan->score, clan->money, clan->skills};
  // An expired skill goes when the clan is next changed (and is saved so:
  // the original only forgot it in memory).
  std::erase_if(clan->skills, [at](const Skill& s) { return s.expires != 0 && s.expires <= at; });
  const auto held = std::ranges::find(clan->skills, change.skill, &Skill::id);
  switch (change.kind) {
    case Kind::Level: clan->level = std::min<uint8_t>(clan->level + 1, max_level); break;
    case Kind::Money: clan->money = applied(clan->money, change.op, change.value); break;
    case Kind::Score: clan->score = applied(clan->score, change.op, change.value); break;
    case Kind::SkillAdd:
      if (held == clan->skills.end() && clan->skills.size() < skill_slots) {
        clan->skills.push_back({change.skill, change.expires});
      }
      break;
    case Kind::SkillRemove:
      if (held != clan->skills.end()) clan->skills.erase(held);
      break;
    case Kind::Contribution: break;
  }
  if (std::tuple{clan->level, clan->score, clan->money, clan->skills} == before) return;
  out.effects.push_back({.kind = Effect::Kind::Vars, .clan = clan->id, .level = clan->level, .score = clan->score,
                         .money = clan->money, .skills = clan->skills});
  inform(clan->id, out);
}

void Core::inform(ClanId id, Out& out) const {
  const auto& clan = clans_.at(id);
  for (const auto who : online_members(id)) {
    if (const auto* m = member(clan, who)) send(who, Packets::mine(Packets::SrvClanCommand::INFO, clan, *m), out);
  }
  standings(id, out);
}

void Core::standings(ClanId clan, Out& out) const {
  for (const auto who : online_members(clan)) show(who, out);
}

}  // namespace Clans
