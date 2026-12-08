#pragma once

#include "crosepacket.h"

#include <array>
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

// Clans (the original's CThreadGUILD):
// members and ranks, founding, inviting and answering, leaving and
// kicks, the master handing over, disbanding, the slogan and notice, the
// roster, chat. The character server keeps the clans of those online;
// packets for characters' clients, what their maps are to show and the
// database work come out.
namespace Clans {

using CharId = uint32_t;
using ClanId = uint32_t;
using Clock = std::chrono::steady_clock;

// Ranks (GPOS_*).
namespace Rank {
constexpr uint8_t penalty = 0, junior = 1, senior = 2, veteran = 3, commander = 4, sub_master = 5, master = 6;
}

// Members a clan of each level (1 to 7) may have.
constexpr std::array<size_t, 7> max_members{15, 20, 25, 30, 36, 43, 50};
// The slogan's and the notice's most characters (their columns').
constexpr size_t slogan_chars = 128, notice_chars = 368;

// Between a clan's mark uploads.
constexpr std::chrono::seconds mark_cooldown{3600};
// Marks a player may ask for at once (a town shows many), and how many more
// each second after.
constexpr double mark_asks_at_once = 30, mark_asks_per_second = 2;

// The highest clan level, and its skill slots (MAX_CLAN_SKILL_SLOT).
constexpr uint8_t max_level = 7;
constexpr size_t skill_slots = 20;

// What the database made of a mark upload.
enum class Marking { Set, TooSoon, Failed };

// How many of `rank` a clan of `level` may have, by promotion.
size_t rank_cap(uint8_t rank, uint8_t level);
// A clan's name: 2 to 20 characters, no spaces or control characters.
bool valid_name(const std::string& name);
// A slogan or notice as kept: no control characters (a notice keeps its
// line breaks), cut to so many characters.
std::string slogan(const std::string& text);
std::string notice(const std::string& text);

// A clan skill, until `expires` (seconds since 1970; 0 for good).
struct Skill {
  int16_t id = 0;
  uint32_t expires = 0;
  bool operator==(const Skill&) const = default;
};

// A quest's change to a member's clan (ISC_CLAN_ADJUST): its level up one,
// its money (the master's only) or score, the member's contribution, a
// skill learned or forgotten.
enum class Op { Set, Add, Sub };
struct Change {
  enum class Kind { Level, Money, Score, Contribution, SkillAdd, SkillRemove };
  Kind kind = Kind::Level;
  Op op = Op::Set;
  int64_t value = 0;
  int16_t skill = 0;
  uint32_t expires = 0;
};

struct Member {
  CharId id = 0;
  std::string name;
  uint8_t rank = Rank::junior;
  int32_t contribution = 0;
  int16_t level = 0;
  int16_t job = 0;
};

struct Clan {
  ClanId id = 0;
  std::string name, slogan, notice;
  uint8_t level = 1;
  int32_t score = 0;
  int64_t money = 0;
  uint16_t mark_back = 0, mark_center = 0;
  std::optional<int64_t> mark_at;  // an uploaded mark's time, in seconds since 1970
  std::vector<Skill> skills;
  std::vector<Member> members;
};

// What others see of a character's clan (tag_CLAN_ID and the name), and
// what its quests ask of it.
struct Tag {
  ClanId id = 0;
  uint16_t mark_back = 0, mark_center = 0;
  uint8_t level = 0, rank = 0;
  std::string name;
  int32_t score = 0;
  int64_t money = 0;
  int16_t members = 0;
  int32_t contribution = 0;
  std::vector<Skill> skills;
};

struct Send {
  CharId to = 0;
  std::shared_ptr<RoseCommon::CRosePacket> packet;
};

// For the map of `who`: its clan now (none: in no clan), and a founding fee
// to give back.
struct Shown {
  CharId who = 0;
  std::optional<Tag> tag;
  bool refund = false;
};

// Database work.
struct Effect {
  // Mark: an upload to keep (`mark_center` its CRC); MarkFor: the mark of
  // `clan` for `who`; Vars: the clan's level, score, money and skills;
  // Contribution: the member's.
  enum class Kind { Load, Found, Join, Leave, SetRank, Texts, Disband, Mark, MarkFor, Vars, Contribution };
  Kind kind = Kind::Load;
  CharId who = 0;
  ClanId clan = 0;
  uint8_t rank = 0;
  std::string name;
  std::optional<std::string> slogan, notice;
  uint16_t mark_back = 0, mark_center = 0;
  std::vector<uint8_t> data;
  uint8_t level = 0;
  int32_t score = 0, contribution = 0;
  int64_t money = 0;
  std::vector<Skill> skills;
};

struct Out {
  std::vector<Send> sends;
  std::vector<Shown> shown;
  std::vector<Effect> effects;
};

class Core {
 public:
  // On a map: its clan is to be loaded (Load); known already, a new level.
  void online(CharId who, const std::string& name, int16_t level, int16_t job, Out& out);
  // Its clan from the database (none: in no clan).
  void loaded(CharId who, std::optional<Clan> clan, Out& out);
  void offline(CharId who, Out& out);

  // GCMD_CREATE, its fee taken by the map: founding is to be tried (Found)
  // or the fee is given back.
  void create(CharId who, const std::string& name, const std::string& slogan, uint16_t back, uint16_t center,
              Out& out);
  // What the database made of a Found: the clan, or none (the name taken).
  void founded(CharId who, std::optional<Clan> clan, Out& out);

  void invite(CharId by, const std::string& name, Out& out);
  void answer(CharId from, const std::string& inviter, bool yes, Out& out);
  void quit(CharId who, Out& out);
  void kick(CharId by, const std::string& name, Out& out);
  void step_rank(CharId by, const std::string& name, bool up, Out& out);
  void hand_over(CharId by, const std::string& name, Out& out);
  void disband(CharId by, Out& out);
  void set_slogan(CharId by, const std::string& text, Out& out);
  void set_notice(CharId by, const std::string& text, Out& out);
  void roster(CharId who, Out& out) const;
  void info(CharId who, Out& out) const;
  void chat(CharId by, const std::string& text, Out& out) const;

  // PAKCS_CLAN_ICON_SET: the master's upload, to keep (Mark) if a mark.
  void set_mark(CharId by, std::vector<uint8_t> upload, Out& out);
  // What the database made of a Mark at `at` (seconds since 1970).
  void marked(const Effect& mark, Marking result, int64_t at, Out& out);
  // PAKCS_CLAN_ICON_REQ: a clan's mark (MarkFor), so many at a time.
  void ask_mark(CharId who, ClanId clan, Clock::time_point now, Out& out);
  // The mark the database has for a MarkFor (none: never uploaded).
  void mark_found(CharId who, ClanId clan, const std::optional<std::vector<uint8_t>>& mark, Out& out);
  // PAKCS_CLAN_ICON_TIMESTAMP: when the clan's mark was uploaded.
  void mark_time(CharId who, Out& out) const;

  // A quest's change to `who`'s clan at `at` (seconds since 1970).
  void adjust(CharId who, uint32_t at, const Change& change, Out& out);

  const Clan* clan_of(CharId who) const;

 private:
  struct Online {
    std::string name;
    int16_t level = 0, job = 0;
    std::optional<ClanId> clan;
    // What is left of its allowance of marks to ask for, and since when.
    double mark_asks = mark_asks_at_once;
    Clock::time_point asked{};
  };
  Clan* clan_of(CharId who);
  Member* member(Clan& clan, CharId who);
  const Member* member(const Clan& clan, CharId who) const;
  std::optional<uint8_t> rank_of(CharId who) const;
  std::string name_of(CharId who) const;
  bool full(const Clan& clan) const;

  void send(CharId to, std::shared_ptr<RoseCommon::CRosePacket> packet, Out& out) const;
  void tell_clan(ClanId clan, std::optional<CharId> but, const std::function<std::shared_ptr<RoseCommon::CRosePacket>()>& make,
                 Out& out) const;
  void show(CharId who, Out& out) const;
  // Every online member's map told its clan anew (its member count, say).
  void standings(ClanId clan, Out& out) const;
  // Every online member told the clan's values, and its map.
  void inform(ClanId clan, Out& out) const;
  void change_rank(Clan& clan, CharId who, uint8_t rank, const std::string& by, Out& out);
  void drop_member(Clan& clan, CharId who, Out& out);
  void dissolve(ClanId clan, Out& out);
  std::vector<CharId> online_members(ClanId clan) const;

  std::unordered_map<CharId, Online> online_;
  std::unordered_map<ClanId, Clan> clans_;
  std::unordered_map<CharId, std::pair<CharId, ClanId>> invites_;  // the invited: by whom, into which
  std::unordered_set<CharId> founding_;
};

}  // namespace Clans
