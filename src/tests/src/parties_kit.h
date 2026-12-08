#pragma once

#include "gtest/gtest.h"

#include "cli_party_reply.h"
#include "cli_party_req.h"
#include "parties.h"

#include <initializer_list>
#include <vector>

// Seven players online on one map, for the character server's parties.
namespace PartiesKit {
using namespace RoseCommon::Packet;
using Parties::CharId;

constexpr uint16_t map = 1;
constexpr CharId ann = 1, bob = 2, cid = 3, dan = 4, eve = 5, fay = 6, gus = 7;
constexpr uint16_t object(CharId id) { return static_cast<uint16_t>(100 + id); }

class PartiesTest : public ::testing::Test {
 protected:
  void SetUp() override {
    for (const auto& [id, name] : std::initializer_list<std::pair<CharId, const char*>>{
             {ann, "Ann"}, {bob, "Bob"}, {cid, "Cid"}, {dan, "Dan"}, {eve, "Eve"}, {fay, "Fay"}, {gus, "Gus"}}) {
      core.enter(id, {name, 10, map, object(id), true}, true, out);
    }
    out.clear();
  }

  // `to` makes a party with `with` (or adds it to the one it leads).
  void party(CharId to, CharId with) {
    const bool join = core.party_of(to).has_value();
    core.request(to, join ? CliPartyReq::JOIN : CliPartyReq::CREATE, object(with), out);
    core.reply(with, join ? CliPartyReply::ACCEPT_JOIN : CliPartyReply::ACCEPT_CREATE, object(to), now, out);
  }

  template <class Packet>
  std::vector<const Packet*> sent(CharId to) const {
    std::vector<const Packet*> found;
    for (const auto& s : out) {
      if (const auto* p = dynamic_cast<const Packet*>(s.packet.get()); p && s.to == to) found.push_back(p);
    }
    return found;
  }
  template <class Packet>
  const Packet* last(CharId to) const {
    const auto all = sent<Packet>(to);
    return all.empty() ? nullptr : all.back();
  }
  std::vector<CharId> members(CharId of) const {
    const auto id = core.party_of(of);
    return id ? core.party(*id)->members : std::vector<CharId>{};
  }

  Parties::Core core;
  Parties::Out out;
  Parties::Clock::time_point now{};
};
}  // namespace PartiesKit
