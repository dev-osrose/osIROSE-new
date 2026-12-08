#include "quests/quest_db.h"

#include <array>
#include <fstream>
#include <stdexcept>

namespace QuestData {
namespace {
// StrToHashKey (the client's Util/classHASH.cpp), with 32-bit unsigned
// longs and a signed char as MSVC built it.
constexpr uint32_t hash_type = 0x9C;
constexpr uint32_t seed1_start = 0xDEADC0DE;
constexpr uint32_t seed2_start = 0x7FED7FED;

// clang-format off
constexpr std::array<uint32_t, 256> table{
    0x697A5, 0x6045C, 0xAB4E2, 0x409E4, 0x71209, 0x32392, 0xA7292, 0xB09FC,
    0x4B658, 0xAAAD5, 0x9B9CF, 0xA326A, 0x8DD12, 0x38150, 0x8E14D, 0x2EB7F,
    0xE0A56, 0x7E6FA, 0xDFC27, 0xB1301, 0x8B4F7, 0xA7F70, 0xAA713, 0x6CC0F,
    0x6FEDF, 0x2EC87, 0xC0F1C, 0x45CA4, 0x30DF8, 0x60E99, 0xBC13E, 0x4E0B5,
    0x6318B, 0x82679, 0x26EF2, 0x79C95, 0x86DDC, 0x99BC0, 0xB7167, 0x72532,
    0x68765, 0xC7446, 0xDA70D, 0x9D132, 0xE5038, 0x2F755, 0x9171F, 0xCB49E,
    0x6F925, 0x601D3, 0x5BD8A, 0x2A4F4, 0x9B022, 0x706C3, 0x28C10, 0x2B24B,
    0x7CD55, 0xCA355, 0xD95F4, 0x727BC, 0xB1138, 0x9AD21, 0xC0ACA, 0xCD928,
    0x953E5, 0x97A20, 0x345F3, 0xBDC03, 0x7E157, 0x96C99, 0x968EF, 0x92AA9,
    0xC2276, 0xA695D, 0x6743B, 0x2723B, 0x58980, 0x66E08, 0x51D1B, 0xB97D2,
    0x6CAEE, 0xCC80F, 0x3BA6C, 0xB0BF5, 0x9E27B, 0xD122C, 0x48611, 0x8C326,
    0xD2AF8, 0xBB3B7, 0xDED7F, 0x4B236, 0xD298F, 0xBE912, 0xDC926, 0xC873F,
    0xD0716, 0x9E1D3, 0x48D94, 0x9BD91, 0x5825D, 0x55637, 0xB2057, 0xBCC6C,
    0x460DE, 0xAE7FB, 0x81B03, 0x34D8F, 0xC0528, 0xC9B59, 0x3D260, 0x6051D,
    0x93757, 0x8027F, 0xB7C34, 0x4A14E, 0xB12B8, 0xE4945, 0x28203, 0xA1C0F,
    0xAA382, 0x46ABB, 0x330B9, 0x5A114, 0xA754B, 0xC68D0, 0x9040E, 0x6C955,
    0xBB1EF, 0x51E6B, 0x9FF21, 0x51BCA, 0x4C879, 0xDFF70, 0x5B5EE, 0x29936,
    0xB9247, 0x42611, 0x2E353, 0x26F3A, 0x683A3, 0xA1082, 0x67333, 0x74EB7,
    0x754BA, 0x369D5, 0x8E0BC, 0xABAFD, 0x6630B, 0xA3A7E, 0xCDBB1, 0x8C2DE,
    0x92D32, 0x2F8ED, 0x7EC54, 0x572F5, 0x77461, 0xCB3F5, 0x82C64, 0x35FE0,
    0x9203B, 0xADA2D, 0xBAEBD, 0xCB6AF, 0xC8C9A, 0x5D897, 0xCB727, 0xA13B3,
    0xB4D6D, 0xC4929, 0xB8732, 0xCCE5A, 0xD3E69, 0xD4B60, 0x89941, 0x79D85,
    0x39E0F, 0x6945B, 0xC37F8, 0x77733, 0x45D7D, 0x25565, 0xA3A4E, 0xB9F9E,
    0x316E4, 0x36734, 0x6F5C3, 0xA8BA6, 0xC0871, 0x42D05, 0x40A74, 0x2E7ED,
    0x67C1F, 0x28BE0, 0xE162B, 0xA1C0F, 0x2F7E5, 0xD505A, 0x9FCC8, 0x78381,
    0x29394, 0x53D6B, 0x7091D, 0xA2FB1, 0xBB942, 0x29906, 0xC412D, 0x3FCD5,
    0x9F2EB, 0x8F0CC, 0xE25C3, 0x7E519, 0x4E7D9, 0x5F043, 0xBBA1B, 0x6710A,
    0x819FB, 0x9A223, 0x38E47, 0xE28AD, 0xB690B, 0x42328, 0x7CF7E, 0xAE108,
    0xE54BA, 0xBA5A1, 0xA09A6, 0x9CAB7, 0xDB2B3, 0xA98CC, 0x5CEBA, 0x9245D,
    0x5D083, 0x8EA21, 0xAE349, 0x54940, 0x8E557, 0x83EFD, 0xDC504, 0xA6059,
    0xB85C9, 0x9D162, 0x7AEB6, 0xBED34, 0xB4963, 0xE367B, 0x4C891, 0x9E42C,
    0xD4304, 0x96EAA, 0xD5D69, 0x866B8, 0x83508, 0x7BAEC, 0xD03FD, 0xDA122,
};
// clang-format on

std::optional<nlohmann::json> read_file(const std::filesystem::path& path) {
  std::ifstream file(path);
  if (!file) return std::nullopt;
  auto json = nlohmann::json::parse(file, nullptr, false);
  if (json.is_discarded()) throw std::runtime_error(path.string() + " is not valid JSON");
  return json;
}

// A list that may be missing or null (no conditions, no rewards).
const nlohmann::json& list(const nlohmann::json& raw, const char* key) {
  static const auto none = nlohmann::json::array();
  const auto at = raw.find(key);
  return at != raw.end() && at->is_array() ? *at : none;
}
}  // namespace

uint32_t hash(std::string_view name) {
  uint32_t seed1 = seed1_start;
  uint32_t seed2 = seed2_start;
  for (const char c : name) {
    const auto upper = (c >= 'a' && c <= 'z') ? static_cast<char>(c - 'a' + 'A') : c;
    const auto ch = static_cast<uint32_t>(static_cast<int32_t>(static_cast<signed char>(upper)));
    seed1 = table[((hash_type << 8) + ch) & 0xFF] ^ (seed1 + seed2);
    seed2 = ch + seed1 + seed2 + (seed2 << 5) + 3;
  }
  return seed1;
}

Db Db::from_json(const nlohmann::json& scripts) {
  Db db;
  for (const auto& script : scripts) {
    const auto patterns = script.find("Patterns");
    if (patterns == script.end() || !patterns->is_array()) continue;
    for (const auto& pattern : *patterns) {
      for (size_t n = 0; n < pattern.size(); ++n) {
        const auto& raw = pattern[n];
        Trigger trigger;
        trigger.name = raw.value("Name", std::string{});
        trigger.hash = hash(trigger.name);
        trigger.check_next = raw.value("CheckNext", false);
        try {
          for (const auto& c : list(raw, "Conditions")) {
            trigger.conditions.push_back(condition_from_json(c));
          }
          for (const auto& r : list(raw, "Rewards")) {
            trigger.rewards.push_back(reward_from_json(r));
          }
        } catch (const nlohmann::json::exception& e) {
          throw std::runtime_error("quest trigger " + trigger.name + ": " + e.what());
        }
        for (const auto& reward : trigger.rewards) {
          if (const auto* later = std::get_if<Reward::Delayed>(&reward)) db.add_server_only(later->trigger);
          if (const auto* zone = std::get_if<Reward::ZoneTrigger>(&reward)) db.add_server_only(zone->trigger);
        }
        // The first of a name is the one the game finds.
        db.by_hash.try_emplace(trigger.hash, db.triggers.size());
        db.triggers.push_back(std::move(trigger));
        db.last_of_pattern.push_back(n + 1 == pattern.size());
      }
    }
  }
  return db;
}

void Db::set_limits(const nlohmann::json& rows) {
  limits.clear();
  for (const auto& row : rows) limits[row.value("Id", uint16_t{0})] = row.value("TimeLimit", uint32_t{0});
}

std::optional<size_t> Db::find(uint32_t key) const {
  const auto at = by_hash.find(key);
  if (at == by_hash.end()) return std::nullopt;
  return at->second;
}

std::optional<size_t> Db::next(size_t index) const {
  if (index >= triggers.size() || !triggers[index].check_next || last_of_pattern[index]) return std::nullopt;
  return index + 1;
}

void Db::mark_owners(const std::map<uint16_t, std::string>& death_triggers) {
  for (const auto& [npc, name] : death_triggers) {
    std::vector<size_t> todo;
    if (const auto first = find(std::string_view{name}); first && !name.empty()) todo.push_back(*first);
    std::unordered_set<size_t> seen;
    while (!todo.empty()) {
      const auto at = todo.back();
      todo.pop_back();
      if (!seen.insert(at).second) continue;
      auto& npcs = owned[at];
      if (std::ranges::find(npcs, npc) == npcs.end()) npcs.push_back(npc);
      if (const auto following = next(at)) todo.push_back(*following);
      for (const auto& reward : triggers[at].rewards) {
        const auto* then = std::get_if<Reward::NextTrigger>(&reward);
        if (!then) continue;
        if (const auto named = find(std::string_view{then->name})) todo.push_back(*named);
      }
    }
  }
}

const std::vector<uint16_t>& Db::owners(size_t index) const {
  static const std::vector<uint16_t> none;
  const auto at = owned.find(index);
  return at == owned.end() ? none : at->second;
}

void Db::add_server_only(std::string_view name) {
  if (!name.empty()) server_triggers.insert(hash(name));
}

uint32_t Db::time_limit(uint16_t quest) const {
  const auto at = limits.find(quest);
  return at == limits.end() ? 0 : at->second;
}

Db load(const std::filesystem::path& dir) {
  Db db;
  if (const auto scripts = read_file(dir / "quest_db.json")) db = Db::from_json(*scripts);
  if (const auto limits = read_file(dir / "quest_limits.json")) db.set_limits(*limits);
  return db;
}
}  // namespace QuestData
