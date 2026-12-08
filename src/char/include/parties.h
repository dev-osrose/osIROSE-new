#pragma once

#include "crosepacket.h"
#include "srv_party_member.h"

#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

// Parties for every map at once (the original's CParty, CPartyBUFF): who is
// in which party, who leads, its rule, level and exp, and where each member
// is. The character server keeps them; requests come in by character id and
// what is to be sent goes out as packets for characters: the client's party
// packets, and ISC_PARTY for the map of each member whose party changed.
namespace Parties {

using CharId = uint32_t;
using Clock = std::chrono::steady_clock;

// Six members at most (Taiwan), whatever the party level.
constexpr size_t max_members = 6;
// The highest party level (MAX_PARTY_LEVEL).
constexpr uint8_t max_level = 50;
// Rule bits (BIT_PARTY_RULE_*).
constexpr uint8_t exp_per_player = 0x01;
constexpr uint8_t item_in_order = 0x80;

struct Person {
  std::string name;
  uint16_t level = 1;
  uint16_t map = 0;
  uint16_t object_id = 0;
  bool online = true;
};

struct Party {
  uint32_t id = 0;
  std::vector<CharId> members;  // the leader first, then in the order they joined
  uint8_t rule = 0;
  uint8_t level = 1;
  uint32_t exp = 0;
  Clock::time_point last_kill{};
};

// A packet for a character.
struct Send {
  CharId to = 0;
  std::shared_ptr<RoseCommon::CRosePacket> packet;
};
using Out = std::vector<Send>;

// Whether a character of `level` may join a party whose members average
// `average`, at party level `party_level` (Check_PartyJoinLEVEL).
bool level_ok(int level, int average, int party_level);
// A level spread of 10 or more shares exp by level whatever the leader chose.
uint8_t enforce_rule(uint8_t rule, const std::vector<int>& levels);
// Exp to the next party level (Get_PartyLevelUpNeedEXP).
uint32_t need_exp(uint8_t level);
// The party's own exp lost over `elapsed` since its last kill.
uint32_t waned_exp(uint8_t level, size_t members, Clock::duration elapsed);
// The party's own exp for a kill `diff` levels above its average (none
// below it), with the map's party exp factors.
uint32_t kill_exp(int diff, int a, int b);

class Core {
 public:
  // Logged in (`login`) or placed on a map with a new object id.
  void enter(CharId who, Person person, bool login, Out& out);
  // Logged out: still a member, shown as gone; the lead passes on.
  void offline(CharId who, Out& out);
  // Went up or down a level.
  void set_level(CharId who, uint16_t level, Out& out);

  // PAKCS_PARTY_REQ: an invite names the other by its object id on the
  // inviter's map, the rest by character id (tag).
  void request(CharId from, uint8_t type, uint32_t target, Out& out);
  // PAKCS_PARTY_REPLY to an invite of the player with object id `inviter`.
  void reply(CharId from, uint8_t type, uint32_t inviter, Clock::time_point now, Out& out);
  // PAKCS_PARTY_RULE: the leader's.
  void set_rule(CharId by, uint8_t rule, Out& out);
  // PAKCS_PARTY_CHAT: to every member.
  void chat(CharId by, const std::string& text, Out& out);
  // A kill by the party `by` leads, near it, of a monster of `mob_level` on
  // a map with party exp factors `a` and `b`: the party's own exp.
  void kill(CharId by, int mob_level, int a, int b, Clock::time_point now, Out& out);

  std::optional<uint32_t> party_of(CharId who) const;
  const Party* party(uint32_t id) const;
  const Person* person(CharId who) const;

 private:
  void invite(CharId from, uint32_t object_id, bool join, Out& out);
  void accept(CharId joiner, CharId inviter, Clock::time_point now, Out& out);
  void leave(CharId who, Out& out);
  void kick(CharId by, CharId tag, Out& out);
  void lead(CharId by, CharId to, Out& out);
  void apply_rule(Party& party, uint8_t wanted, Out& out);
  // The first member online leads (the rest keep their order); false if
  // none is online.
  bool pass_lead(Party& party);
  void destroy(uint32_t id, Out& out);
  void forget_if_offline(CharId who);
  // ISC_PARTY to `who`'s map: its party now (none when 0).
  void tell_map(CharId who, const Party* party, Out& out);
  void tell_maps(const Party& party, Out& out);
  // To `who`: the party's level and exp (PAKWC_PARTY_LEVELEXP), `up` when
  // it is a new level.
  void tell_level(CharId who, const Party& party, bool up, Out& out) const;
  // To `who`: the party's level and exp, and the other members.
  void tell_list(CharId who, const Party& party, Out& out);
  RoseCommon::Packet::SrvPartyMember::PartyMember row(CharId who) const;
  void send(CharId to, std::shared_ptr<RoseCommon::CRosePacket> packet, Out& out) const;
  // PAKWC_PARTY_REPLY of `type` about `source` (an object id or a tag).
  void reply(CharId to, uint8_t type, uint32_t source, Out& out) const;
  int average_level(const Party& party) const;
  std::optional<CharId> on_map(uint16_t map, uint16_t object_id) const;
  uint16_t object_id(CharId who) const;
  Party* led_by(CharId who);

  std::unordered_map<CharId, Person> people_;
  std::unordered_map<uint32_t, Party> parties_;
  std::unordered_map<CharId, uint32_t> party_of_;
  // The invited, by whom, and whether to join a party (else to make one).
  std::unordered_map<CharId, std::pair<CharId, bool>> invites_;
  uint32_t next_ = 0;
};

}  // namespace Parties
