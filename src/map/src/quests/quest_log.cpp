#include "quests/quest_log.h"

#include "quests/quest_db.h"

#include "connection.h"
#include "json.hpp"

#include <algorithm>

using Component::Quests;
using RoseCommon::Packet::SrvQuestData;

namespace QuestLog {
namespace {
constexpr uint16_t switches_per_word = 32;

template <class To, size_t N>
auto bits(const std::array<int16_t, N>& from) {
  std::array<To, N> to{};
  std::ranges::transform(from, to.begin(), [](int16_t v) { return static_cast<To>(v); });
  return to;
}

// Up to the array's size of `from[key]`; what is not there stays 0.
template <class T, size_t N>
void read(const nlohmann::json& from, const char* key, std::array<T, N>& to) {
  const auto at = from.find(key);
  if (at == from.end() || !at->is_array()) return;
  for (size_t n = 0; n < std::min(N, at->size()); ++n) to[n] = (*at)[n].get<T>();
}

SrvQuestData::Item wire(const Component::QuestItem& item) {
  SrvQuestData::Header header{};
  header.set_type(item.type);
  header.set_id(item.id);
  SrvQuestData::Data data{};
  data.set_count(item.count);
  SrvQuestData::Item to{};
  to.set_header(header);
  to.set_data(data);
  return to;
}
}  // namespace

bool switch_on(const Quests& q, uint16_t n) {
  const size_t word = n / switches_per_word;
  return word < q.switches.size() && (q.switches[word] & (1u << (n % switches_per_word))) != 0;
}

void set_switch(Quests& q, uint16_t n, bool on) {
  const size_t word = n / switches_per_word;
  if (word >= q.switches.size()) return;
  const uint32_t bit = 1u << (n % switches_per_word);
  q.switches[word] = on ? q.switches[word] | bit : q.switches[word] & ~bit;
}

std::optional<uint8_t> slot_of(const Quests& q, uint16_t id) {
  if (id == 0) return {};
  const auto at = std::ranges::find(q.quests, id, &Component::Quest::id);
  if (at == q.quests.end()) return {};
  return static_cast<uint8_t>(at - q.quests.begin());
}

std::optional<uint8_t> free_slot(const Quests& q) {
  const auto at = std::ranges::find(q.quests, uint16_t{0}, &Component::Quest::id);
  if (at == q.quests.end()) return {};
  return static_cast<uint8_t>(at - q.quests.begin());
}

SrvQuestData packet(const Quests& q) {
  auto p = SrvQuestData::create();
  p.set_episodes(bits<uint16_t>(q.episodes));
  p.set_jobs(bits<uint16_t>(q.jobs));
  p.set_planets(bits<uint16_t>(q.planets));
  p.set_unions(bits<uint16_t>(q.unions));
  p.set_switches(q.switches);
  for (size_t slot = 0; slot < q.quests.size(); ++slot) {
    const auto& quest = q.quests[slot];
    if (quest.id == 0) continue;
    SrvQuestData::Quest to{};
    to.set_id(quest.id);
    to.set_timer(quest.expires);
    to.set_vars(bits<uint16_t>(quest.vars));
    to.set_switches(quest.switches);
    for (size_t n = 0; n < quest.items.size(); ++n) {
      if (quest.items[n].type != 0) to.set_items(wire(quest.items[n]), n);
    }
    p.set_quests(to, slot);
  }
  return p;
}

std::string to_json(const Quests& q) {
  auto quests = nlohmann::json::array();
  for (size_t slot = 0; slot < q.quests.size(); ++slot) {
    const auto& quest = q.quests[slot];
    if (quest.id == 0) continue;
    auto items = nlohmann::json::array();
    for (size_t n = 0; n < quest.items.size(); ++n) {
      const auto& item = quest.items[n];
      if (item.type == 0) continue;
      items.push_back({{"slot", n}, {"item_type", item.type}, {"item_id", item.id}, {"count", item.count}});
    }
    quests.push_back({{"slot", slot},
                      {"id", quest.id},
                      {"expires", quest.expires},
                      {"vars", quest.vars},
                      {"switches", quest.switches},
                      {"items", items}});
  }
  return nlohmann::json{{"episodes", q.episodes}, {"jobs", q.jobs},         {"planets", q.planets},
                        {"unions", q.unions},     {"switches", q.switches}, {"quests", quests}}
      .dump();
}

Quests from_json(const std::string& text) {
  const auto j = nlohmann::json::parse(text, nullptr, false);
  if (!j.is_object()) return {};
  Quests q{};
  try {
    read(j, "episodes", q.episodes);
    read(j, "jobs", q.jobs);
    read(j, "planets", q.planets);
    read(j, "unions", q.unions);
    read(j, "switches", q.switches);
    for (const auto& quest : j.value("quests", nlohmann::json::array())) {
      const auto slot = quest.value("slot", q.quests.size());
      if (slot >= q.quests.size()) continue;
      auto& to = q.quests[slot];
      to.id = quest.value("id", uint16_t{0});
      to.expires = quest.value("expires", uint32_t{0});
      to.switches = quest.value("switches", uint32_t{0});
      read(quest, "vars", to.vars);
      for (const auto& item : quest.value("items", nlohmann::json::array())) {
        const auto n = item.value("slot", to.items.size());
        if (n >= to.items.size()) continue;
        to.items[n] = {item.value("item_type", uint8_t{0}), item.value("item_id", uint16_t{0}),
                       item.value("count", uint32_t{0})};
      }
    }
  } catch (const nlohmann::json::exception&) {
    return {};
  }
  return q;
}

Quests load(sqlpp::mysql::connection& db, uint32_t character) {
  Core::QuestDataTable table{};
  for (const auto& row : db(sqlpp::select(table.data).from(table).where(table.charId == character))) {
    return from_json(std::string{row.data});
  }
  return {};
}

void save(sqlpp::mysql::connection& db, uint32_t character, const Quests& q) {
  Core::QuestDataTable table{};
  db.start_transaction();
  try {
    db(sqlpp::delete_from(table).where(table.charId == character));
    db(sqlpp::insert_into(table).set(table.charId = character, table.data = to_json(q)));
    db.commit_transaction();
  } catch (...) {
    db.rollback_transaction();
    throw;
  }
}
void clamp_expiries(Component::Quests& quests, const QuestData::Db& db, uint32_t world_time) {
  for (auto& quest : quests.quests) {
    if (const auto limit = db.time_limit(quest.id); limit > 0) {
      quest.expires = std::min(quest.expires, world_time + limit);
    }
  }
}
}  // namespace QuestLog
