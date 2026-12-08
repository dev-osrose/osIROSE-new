#include "quests/objects.h"

#include "components/basic_info.h"
#include "connection.h"
#include "json.hpp"
#include "components/event_object.h"
#include "components/npc.h"
#include "entity_system.h"
#include "outbox.h"
#include "srv_announce_chat.h"
#include "srv_event_status.h"
#include "srv_normal_chat.h"
#include "srv_npc_show.h"
#include "srv_shout_chat.h"

#include <algorithm>

namespace QuestObjects {
namespace {
constexpr size_t status = 0;
// Reward 012's ways of saying it.
constexpr uint8_t say_chat = 0;
constexpr uint8_t say_shout = 1;
constexpr uint8_t say_announce = 2;

void show_status(Registry& registry, Entity entity, int16_t value) {
  registry.ctx<Outbox>().send(
      Outbox::To::Nearby, entity,
      RoseCommon::Packet::SrvEventStatus::create(registry.get<Component::BasicInfo>(entity).id, value));
}
}  // namespace

NpcVars load(sqlpp::mysql::connection& db) {
  Core::NpcVariableTable table{};
  NpcVars vars;
  for (const auto& row : db(sqlpp::select(table.npcId, table.vars).from(table))) {
    const auto saved = nlohmann::json::parse(std::string{row.vars}, nullptr, false);
    if (!saved.is_array()) continue;
    auto& npc = vars.by_npc[static_cast<uint16_t>(row.npcId)];
    for (size_t n = 0; n < std::min(saved.size(), var_count); ++n) {
      if (!saved[n].is_number_integer()) continue;
      npc[n] = static_cast<int16_t>(std::clamp<int64_t>(saved[n].get<int64_t>(), INT16_MIN, INT16_MAX));
    }
  }
  return vars;
}

void save(sqlpp::mysql::connection& db, NpcVars& vars) {
  Core::NpcVariableTable table{};
  db.start_transaction();
  try {
    for (const auto npc : vars.changed) {
      db(sqlpp::delete_from(table).where(table.npcId == npc));
      db(sqlpp::insert_into(table).set(table.npcId = npc, table.vars = nlohmann::json(vars.by_npc[npc]).dump()));
    }
    db.commit_transaction();
  } catch (...) {
    db.rollback_transaction();
    throw;
  }
  vars.changed.clear();
}

void restore(Registry& registry, NpcVars saved) {
  saved.changed.clear();
  auto& vars = registry.ctx_or_set<NpcVars>() = std::move(saved);
  for (const auto [entity, npc] : registry.view<Component::Npc>().each()) {
    if (const auto at = vars.by_npc.find(npc.id); at != vars.by_npc.end()) {
      npc.event_status = static_cast<uint16_t>(at->second[status]);
    }
  }
}

int16_t npc_var(const Registry& registry, uint16_t npc, size_t n) {
  const auto* vars = registry.try_ctx<NpcVars>();
  if (!vars || n >= var_count) return 0;
  const auto at = vars->by_npc.find(npc);
  return at == vars->by_npc.end() ? 0 : at->second[n];
}

void set_npc_var(EntitySystem& es, uint16_t npc, size_t n, int16_t value) {
  auto& registry = es.registry();
  if (n >= var_count) return;
  auto& vars = registry.ctx_or_set<NpcVars>();
  auto& var = vars.by_npc[npc][n];
  if (var == value) return;
  var = value;
  vars.changed.insert(npc);
  if (n != status) return;
  for (const auto [entity, shown] : registry.view<Component::Npc>().each()) {
    if (shown.id != npc) continue;
    shown.event_status = static_cast<uint16_t>(value);
    show_status(registry, entity, value);
  }
}

void set_event_var(EntitySystem& es, Entity event, size_t n, int16_t value) {
  auto& registry = es.registry();
  if (n >= var_count) return;
  auto& var = registry.get<Component::EventObject>(event).vars[n];
  if (var == value) return;
  var = value;
  if (n == status) show_status(registry, event, value);
}

RoseCommon::Packet::SrvEventAdd appearance(const Registry& registry, Entity event) {
  const auto& object = registry.get<Component::EventObject>(event);
  return RoseCommon::Packet::SrvEventAdd::create(registry.get<Component::BasicInfo>(event).id, object.block_x,
                                                 object.block_y, object.event_id, object.vars[status]);
}

bool say(EntitySystem& es, Entity npc, uint8_t kind, uint32_t string) {
  using namespace RoseCommon::Packet;
  if (kind > say_announce) return false;
  auto& registry = es.registry();
  const auto& data = es.game_data();
  const auto text = data.quest_strings.find(string);
  if (text == data.quest_strings.end()) return true;
  const auto name = data.npc_names.find(registry.get<Component::Npc>(npc).id);
  const std::string speaker = name == data.npc_names.end() ? std::string{} : name->second;
  auto& outbox = registry.ctx<Outbox>();
  if (kind == say_chat) {
    outbox.send(Outbox::To::Nearby, npc, SrvNormalChat::create(registry.get<Component::BasicInfo>(npc).id, text->second));
  } else if (kind == say_shout) {
    outbox.send(Outbox::To::Map, npc, SrvShoutChat::create(speaker, text->second));
  } else {
    outbox.send(Outbox::To::Map, npc, SrvAnnounceChat::create(text->second, speaker));
  }
  return true;
}

void show_npc(EntitySystem& es, Entity npc, uint8_t op) {
  auto& registry = es.registry();
  const bool hide = op == 0 || (op != 1 && !registry.all_of<Component::NpcHidden>(npc));
  if (hide) {
    registry.emplace_or_replace<Component::NpcHidden>(npc);
  } else {
    registry.remove<Component::NpcHidden>(npc);
  }
  registry.ctx<Outbox>().send(
      Outbox::To::Nearby, npc,
      RoseCommon::Packet::SrvNpcShow::create(registry.get<Component::BasicInfo>(npc).id, hide ? 0 : 1));
}
}  // namespace QuestObjects
