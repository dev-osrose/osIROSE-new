#pragma once

#include "quests/conditions.h"
#include "quests/rewards.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

// The quest triggers (quest_db.json) and the quests' time limits
// (quest_limits.json). A client and other triggers start a trigger by its
// name, on the wire by its hash. When a trigger's conditions do not all hold
// and it checks the next, the next of its pattern is tried instead.
namespace QuestData {
// The game's string hash (StrToHashKey): case-insensitive, as the client
// computes it.
uint32_t hash(std::string_view name);

// One trigger: when all of its conditions hold, its rewards are given.
struct Trigger {
  std::string name;
  uint32_t hash = 0;
  bool check_next = false;
  std::vector<AnyCondition> conditions;
  std::vector<AnyReward> rewards;
};

class Db {
 public:
  // Throws std::runtime_error naming the trigger with a bad condition or
  // reward.
  static Db from_json(const nlohmann::json& scripts);
  void set_limits(const nlohmann::json& limits);

  size_t size() const { return triggers.size(); }
  // Where the trigger with hash `hash` is (the first of that name).
  std::optional<size_t> find(uint32_t hash) const;
  std::optional<size_t> find(std::string_view name) const { return find(QuestData::hash(name)); }
  const Trigger& at(size_t index) const { return triggers[index]; }
  // The trigger tried when the one at `index` fails: the next of its
  // pattern, if it checks the next and is not the pattern's last.
  std::optional<size_t> next(size_t index) const;
  // Quest `quest`'s time limit (LIST_QUEST column 1); 0 for none.
  uint32_t time_limit(uint16_t quest) const;
  // Triggers only the server runs: those rewards run later (013) or
  // map-wide (019), and the maps' join, kill and dead triggers added here.
  void add_server_only(std::string_view name);
  bool server_only(uint32_t hash) const { return server_triggers.contains(hash); }
  // Marks the triggers of each NPC's death trigger (by NPC id), its
  // check-next followers and the next triggers its rewards name: they run
  // only right after that NPC's death (m_iOwerNpcIDX).
  void mark_owners(const std::map<uint16_t, std::string>& death_triggers);
  // The NPCs whose death the trigger at `index` belongs to; none for one
  // anyone may run.
  const std::vector<uint16_t>& owners(size_t index) const;

 private:
  std::vector<Trigger> triggers;
  std::vector<bool> last_of_pattern;
  std::unordered_map<uint32_t, size_t> by_hash;
  std::unordered_map<uint16_t, uint32_t> limits;
  std::unordered_set<uint32_t> server_triggers;
  std::unordered_map<size_t, std::vector<uint16_t>> owned;
};

// `dir`/quest_db.json and quest_limits.json; an empty table without them.
Db load(const std::filesystem::path& dir);
}  // namespace QuestData
