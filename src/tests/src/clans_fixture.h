#pragma once

#include "clans.h"
#include "srv_clan_command.h"

#include <algorithm>

// The clan core's tests: a clan, members online, what they were told.

using namespace RoseCommon::Packet;
using namespace Clans;
using Result = SrvClanCommand::ClanResult;

namespace ClansFixture {
Member member(CharId id, const char* name, uint8_t rank) { return {id, name, rank, 0, 50, 211}; }

// The Wolves (id 7): Ann the master (1), Bob a commander (2), Cid a junior (3).
Clan wolves(std::vector<Member> members = {member(1, "Ann", Rank::master), member(2, "Bob", Rank::commander),
                                           member(3, "Cid", Rank::junior)}) {
  Clan c;
  c.id = 7;
  c.name = "Wolves";
  c.slogan = "Howl";
  c.members = std::move(members);
  return c;
}

class ClansTest : public ::testing::Test {
 protected:
  // Online: the clan's members given, and others not in a clan.
  void with(const Clan& clan, std::vector<std::pair<CharId, const char*>> others = {}) {
    for (const auto& m : clan.members) {
      core.online(m.id, m.name, m.level, m.job, out);
      core.loaded(m.id, clan, out);
    }
    for (const auto& [id, name] : others) {
      core.online(id, name, 40, 111, out);
      core.loaded(id, std::nullopt, out);
    }
    out = {};
  }
  template <class Packet = SrvClanCommand>
  std::vector<const Packet*> told(CharId to) const {
    std::vector<const Packet*> found;
    for (const auto& s : out.sends) {
      if (const auto* p = dynamic_cast<const Packet*>(s.packet.get()); p && s.to == to) found.push_back(p);
    }
    return found;
  }
  const SrvClanCommand* first(CharId to, Result result) const {
    for (const auto* p : told(to)) {
      if (p->get_result() == result) return p;
    }
    return nullptr;
  }
  std::optional<std::optional<Tag>> shown(CharId who) const {
    std::optional<std::optional<Tag>> last;
    for (const auto& s : out.shown) {
      if (s.who == who) last = s.tag;
    }
    return last;
  }
  bool refunded(CharId who) const {
    return std::ranges::any_of(out.shown, [who](const Shown& s) { return s.who == who && s.refund; });
  }

  Clans::Core core;
  Out out;
};
}  // namespace ClansFixture

using namespace ClansFixture;
