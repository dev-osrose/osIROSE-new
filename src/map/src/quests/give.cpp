#include "quests/engine.h"

#include "combat/battle_stats.h"
#include "combat/experience.h"
#include "components/basic_info.h"
#include "components/event_object.h"
#include "components/call_in.h"
#include "components/guild.h"
#include "components/inventory.h"
#include "components/npc.h"
#include "components/level.h"
#include "components/party.h"
#include "components/life.h"
#include "components/magic.h"
#include "components/position.h"
#include "components/quests.h"
#include "components/revive_point.h"
#include "components/stats.h"
#include "entity_system.h"
#include "outbox.h"
#include "quests/abilities.h"
#include "quests/clan.h"
#include "quests/give_items.h"
#include "quests/objects.h"
#include "quests/quest_log.h"
#include "quests/resets.h"
#include "quests/timers.h"
#include "quests/vars.h"
#include "quests/world.h"
#include "skills/learning.h"
#include "srv_quest_reward_add_value.h"
#include "srv_quest_reward_money.h"
#include "srv_quest_reward_set_value.h"

#include <algorithm>
#include <limits>

namespace QuestEngine {
namespace {
using namespace QuestData;

// The selected quest's variable that doubles a money reward (equation 2).
constexpr size_t money_var = 9;
// Reward 005's targets.
constexpr uint8_t target_exp = 0;
constexpr uint8_t target_money = 1;
constexpr uint8_t target_item = 2;
// Ability operators: set, add, subtract.
constexpr uint8_t op_set = 5;
constexpr uint8_t op_subtract = 7;
// Reward 008's centres: the player, the selected NPC or event object, a place.
constexpr uint8_t spawn_at_player = 0;
constexpr uint8_t spawn_at_npc = 1;
constexpr uint8_t spawn_at_event = 2;
constexpr uint8_t spawn_at_place = 3;
constexpr int32_t max_spawned = 100;
// Reward 020's teams: this plus the player's object id.
constexpr int32_t pvp_team_base = 100;
// Reward 020's teams by the clan and by the party (Set_TeamNoFromClanIDX,
// Set_TeamNoFromPartyIDX).
constexpr int team_by_party = 2;
constexpr int team_by_clan = 1;

int32_t told(int64_t value) {
  return static_cast<int32_t>(
      std::clamp<int64_t>(value, std::numeric_limits<int32_t>::min(), std::numeric_limits<int32_t>::max()));
}

struct Giver {
  EntitySystem& es;
  Entity entity;
  const Context& ctx;
  Selection& sel;
  std::optional<Teleport>& teleport;

  Registry& registry() const { return es.registry(); }
  Component::Quests& quests() const { return registry().get<Component::Quests>(entity); }
  Component::Quest* selected() const {
    return sel.slot && quests().quests[*sel.slot].id != 0 ? &quests().quests[*sel.slot] : nullptr;
  }
  template <class Packet>
  void tell(Packet&& packet) const {
    registry().ctx<Outbox>().send(Outbox::To::Entity, entity, std::forward<Packet>(packet));
  }

  // When quest `id` added now runs out (SetID): its time limit from now; 0
  // for none.
  uint32_t expiry(uint16_t id) const {
    const auto limit = es.game_data().quests.time_limit(id);
    return limit > 0 ? ctx.world_time + limit : 0;
  }

  // CCal::Get_RewardVALUE with the world reward rate at 100 and no fame:
  // integer arithmetic, left to right, as the client.
  int64_t reward_value(uint8_t equation, int64_t s, int64_t dup) const {
    const int64_t charm = registry().get<Component::Stats>(entity).charm;
    const int64_t level = registry().get<Component::Level>(entity).level;
    constexpr int64_t fame = 0;
    constexpr int64_t world = 100;
    switch (equation) {
      case 0:
        return (s + 30) * (charm + 10) * world * (fame + 20) / (level + 70) / 30000 + s;
      case 1:
        return s * (level + 3) * (level + charm / 2 + 40) * world / 10000;
      case 2:
        return s * dup;
      case 3:
      case 5:
        return (s + 20) * (charm + 10) * world * (fame + 20) / (level + 70) / 30000 + s;
      case 4:
        return (s + 2) * (level + charm + 40) * (fame + 40) * world / 140000;
      case 6:
        return (s + 20) * (level + charm) * (fame + 20) * world / 3000000 + s;
      default:
        return s;
    }
  }

  bool operator()(const Reward::Quest& r) const {
    if (r.quest < 0 || r.quest > UINT16_MAX) return false;
    const auto id = static_cast<uint16_t>(r.quest);
    auto* quest = selected();
    switch (r.op) {
      case 0:  // drop the selected quest
        if (!quest) return false;
        *quest = {};
        return true;
      case 1: {  // add (Quest_Append): one it has starts over in its slot; not selected
        auto slot = QuestLog::slot_of(quests(), id);
        if (!slot) slot = QuestLog::free_slot(quests());
        if (!slot) return false;
        quests().quests[*slot] = {.id = id, .expires = expiry(id)};
        return true;
      }
      case 2:  // the selected quest becomes `id`, its variables kept
        if (!quest) return false;
        quest->id = id;
        // A limit restarts; without one the old one stays.
        if (const auto expires = expiry(id); expires > 0) quest->expires = expires;
        return true;
      case 3:  // the selected quest starts over as `id`
        if (!quest) return false;
        *quest = {.id = id, .expires = expiry(id)};
        return true;
      case 4:  // select it
        if (const auto slot = QuestLog::slot_of(quests(), id)) {
          sel.slot = slot;
          return true;
        }
        return false;
      default:
        return true;
    }
  }

  // 001: take (op 0) or give an item; a party's share: no parties here.
  bool operator()(const Reward::Item& r) const {
    if (r.party) return true;
    const auto item = QuestItems::split(r.item);
    if (!item) return false;
    const auto [type, id] = *item;
    const auto count = static_cast<uint32_t>(std::max(r.count, 1));
    if (type == QuestItems::quest_item) {
      auto* quest = selected();
      if (r.op == 0) return quest && QuestItems::quest_take(*quest, id, count);
      // Nowhere to put it: nothing, as on the client.
      if (quest) QuestItems::quest_add(*quest, id, count);
      return true;
    }
    return r.op == 0 ? QuestItems::take(es, entity, type, id, count) : QuestItems::give(es, entity, type, id, count);
  }

  bool variables(const std::vector<Variable>& list) const {
    return std::ranges::all_of(list, [&](const Variable& v) {
      const auto current = QuestVars::get(quests(), sel.slot, v.type, v.variable, ctx.world_time);
      return current && QuestVars::set(quests(), sel.slot, v.type, v.variable,
                                       QuestVars::apply(v.op, *current, static_cast<int16_t>(v.value)));
    });
  }
  bool operator()(const Reward::QuestVariables& r) const { return variables(r.variables); }
  bool operator()(const Reward::Variables& r) const { return variables(r.variables); }

  // 003: abilities set or changed; the client is told what they are now (a
  // limit may have held one back).
  bool operator()(const Reward::Abilities& r) const {
    using RoseCommon::Packet::SrvQuestRewardAddValue;
    using RoseCommon::Packet::SrvQuestRewardSetValue;
    bool limits = false;
    const bool done = std::ranges::all_of(r.abilities, [&](const Ability& a) {
      if (a.op < op_set || a.op > op_subtract) return true;
      const auto before = QuestAbilities::get(registry(), entity, a.ability);
      const int64_t delta = a.op == op_subtract ? -int64_t{a.value} : a.value;
      // The client would let money go below zero.
      if (a.ability == QuestAbilities::money && a.op != op_set && before + delta < 0) return false;
      if (!QuestAbilities::set(registry(), entity, a.ability, a.op == op_set ? a.value : before + delta)) return false;
      const auto now = QuestAbilities::get(registry(), entity, a.ability);
      if (a.op == op_set) {
        tell(SrvQuestRewardSetValue::create(static_cast<SrvQuestRewardSetValue::QuestRewardValueType>(a.ability),
                                            told(now)));
      } else {
        // What was added: the client's short += would wrap past a limit.
        tell(SrvQuestRewardAddValue::create(static_cast<SrvQuestRewardAddValue::QuestRewardValueType>(a.ability),
                                            told(now - before)));
      }
      limits |= QuestAbilities::feeds_limits(a.ability);
      if (a.ability == QuestAbilities::team && now != before) QuestWorld::team_shown_again(es, entity);
      if (a.ability == QuestAbilities::clan_score) QuestClan::score(es, entity, a.op == op_set ? a.value : delta, a.op == op_set);
      return true;
    });
    if (limits) Battle::refresh(registry(), entity);
    return done;
  }

  // 005: experience, money or an item by one of the game's equations.
  bool operator()(const Reward::Calculated& r) const {
    if (r.party) return true;
    switch (r.target) {
      case target_exp:
        Battle::earn(es, entity, static_cast<uint64_t>(std::max<int64_t>(reward_value(r.equation, r.value, 0), 0)), 0);
        return true;
      case target_money: {
        auto* quest = selected();
        if (!quest) return false;
        const int64_t dup = quest->vars[money_var];
        quest->vars[money_var] = 0;
        auto& zuly = registry().get<Component::Inventory>(entity).zuly;
        zuly = std::max<int64_t>(zuly + reward_value(r.equation, r.value, dup), 0);
        tell(RoseCommon::Packet::SrvQuestRewardMoney::create(zuly));
        return true;
      }
      case target_item: {
        const auto item = QuestItems::split(r.item);
        if (!item) return false;
        const auto [type, id] = *item;
        const auto* def = es.game_data().item(type, id);
        uint32_t count = 1;
        if (type == QuestItems::quest_item || (def && def->is_stackable)) {
          const auto value = reward_value(r.equation, r.value, 0);
          if (value <= 0) return true;
          count = static_cast<uint32_t>(std::min<int64_t>(value, RoseCommon::MAX_STACK));
        }
        if (type == QuestItems::quest_item) {
          if (auto* quest = selected()) QuestItems::quest_add(*quest, id, count);
          return true;
        }
        return QuestItems::give(es, entity, type, id, count);
      }
      default:
        return true;
    }
  }

  // 006: HP and MP to a share of their limits (the client does it too).
  bool operator()(const Reward::Restore& r) const {
    auto& life = registry().get<Component::Life>(entity);
    auto& magic = registry().get<Component::Magic>(entity);
    life.hp = std::max<int32_t>(static_cast<int32_t>(int64_t{life.maxHp} * r.hp_percent / 100), 1);
    magic.mp = std::max<int32_t>(static_cast<int32_t>(int64_t{magic.maxMp} * r.mp_percent / 100), 1);
    return true;
  }

  bool operator()(const Reward::Teleport& r) const {
    teleport = Teleport{r.map, static_cast<float>(r.x), static_cast<float>(r.y), r.party};
    return true;
  }

  bool operator()(const Reward::NextTrigger& r) const {
    if (r.name.empty()) return false;
    sel.next = hash(r.name);
    return true;
  }

  // 014: a skill learned or forgotten.
  bool operator()(const Reward::Skill& r) const {
    auto& reg = registry();
    if (r.op != 0) {
      const auto slot = Skillset::grant(reg, entity, r.skill);
      if (!slot) return false;
      Skillset::tell(reg, entity, Skillset::LearnResult::SUCCEEDED, *slot, r.skill);
    } else {
      const auto forgotten = Skillset::forget(reg, entity, r.skill);
      if (!forgotten) return false;
      Skillset::forgot(reg, entity, *forgotten);
    }
    Skillset::changed(reg, entity);
    return true;
  }

  bool operator()(const Reward::ResetStats&) const { return QuestResets::stats(registry(), entity); }

  // 011: a variable of the selected NPC or event object.
  bool operator()(const Reward::ObjectVariable& r) const {
    if (r.variable >= QuestObjects::var_count) return false;
    if (r.who == 0 && sel.npc) {
      const auto now = QuestObjects::npc_var(registry(), *sel.npc, r.variable);
      QuestObjects::set_npc_var(es, *sel.npc, r.variable, static_cast<int16_t>(QuestVars::apply(r.op, now, r.value)));
      return true;
    }
    if (r.who == 1 && sel.event) {
      const auto event = ctx.events[*sel.event].entity;
      const auto now = registry().get<Component::EventObject>(event).vars[r.variable];
      QuestObjects::set_event_var(es, event, r.variable, static_cast<int16_t>(QuestVars::apply(r.op, now, r.value)));
      return true;
    }
    return false;
  }

  // The selected NPC on this map: its entity.
  Entity selected_npc() const {
    if (!sel.npc) return entt::null;
    const auto map = registry().get<Component::Position>(entity).map;
    for (const auto [npc_entity, npc, pos] : registry().view<Component::Npc, Component::Position>().each()) {
      if (npc.id == *sel.npc && pos.map == map) return npc_entity;
    }
    return entt::null;
  }

  // 034: the selected NPC hidden, shown or toggled.
  bool operator()(const Reward::ShowNpc& r) const {
    const auto npc = selected_npc();
    if (npc == entt::null) return false;
    QuestObjects::show_npc(es, npc, r.op);
    return true;
  }

  // 012: the selected NPC says a quest string to those around, as a shout
  // or to the map (Send_gsv_CHAT, SHOUT, ANNOUNCE_CHAT).
  bool operator()(const Reward::Message& r) const {
    const auto npc = selected_npc();
    return npc != entt::null && QuestObjects::say(es, npc, r.kind, static_cast<uint32_t>(std::max(r.string, 0)));
  }

  // 008: monsters around the player, the selected NPC or event object, or
  // a place; each within `range` on either axis, with no spawn point.
  bool operator()(const Reward::Spawn& r) const {
    const auto& pos = registry().get<Component::Position>(entity);
    std::optional<std::pair<float, float>> centre;
    if (r.who == spawn_at_player) centre = {pos.x, pos.y};
    if (r.who == spawn_at_npc) {
      const auto npc = std::ranges::find(ctx.npcs, sel.npc.value_or(0), &Npc::id);
      if (sel.npc && npc != ctx.npcs.end()) centre = {npc->x, npc->y};
    }
    if (r.who == spawn_at_event && sel.event) centre = {ctx.events[*sel.event].x, ctx.events[*sel.event].y};
    if (r.who == spawn_at_place) {
      // Each map server places only on its own map.
      if (r.map != pos.map) return true;
      centre = {static_cast<float>(r.x), static_cast<float>(r.y)};
    }
    if (!centre) return false;
    const int32_t range = std::max(r.range, 0);
    // 0 to 2 range less range (Roll gives 1 + RANDOM(n)).
    const auto offset = [&] { return ctx.roll ? static_cast<float>(ctx.roll(2 * range + 1) - 1 - range) : 0.f; };
    for (int32_t n = 0; n < std::clamp(r.count, 0, max_spawned); ++n) {
      const float x = centre->first + offset();
      const float y = centre->second + offset();
      registry().emplace<Component::CallIn>(registry().create(), r.monster, pos.map, x, y, entt::null, ctx.now, r.team);
    }
    return true;
  }

  // 013: the selected NPC runs a trigger later (in place of one it was
  // waiting to); an event object's (1): not in the game's data.
  bool operator()(const Reward::Delayed& r) const {
    const auto npc = r.who == 0 ? selected_npc() : entt::null;
    if (npc == entt::null) return false;
    registry().emplace_or_replace<QuestTimers::Later>(npc, ctx.now + std::chrono::seconds{r.seconds},
                                                      hash(r.trigger));
    return true;
  }

  // 019: every player of this map (of a team, 0 any) runs a trigger at the
  // next tick; another map's players are its server's.
  bool operator()(const Reward::ZoneTrigger& r) const {
    if (!r.trigger.empty() && r.map == registry().get<Component::Position>(entity).map) {
      registry().ctx<QuestTimers::ZoneRuns>().runs.push_back({r.team, hash(r.trigger)});
    }
    return true;
  }

  bool operator()(const Reward::Switch& r) const {
    QuestLog::set_switch(quests(), r.number, r.op != 0);
    return true;
  }

  bool operator()(const Reward::Other& r) const {
    switch (r.kind) {
      case 16: {  // one word of switches cleared
        const auto group = r.fields.value("Group", quests().switches.size());
        if (group < quests().switches.size()) quests().switches[group] = 0;
        return true;
      }
      case 17:  // every switch cleared
        quests().switches = {};
        return true;
      case 21: {  // where it revives, on this map (Set_RevivePOS)
        auto& pos = registry().get<Component::Position>(entity);
        pos.spawn = pos.map;
        registry().emplace_or_replace<Component::RevivePoint>(entity, r.fields.value("X", 0.f),
                                                              r.fields.value("Y", 0.f));
        return true;
      }
      case 20: {  // a team: 100 + its object id, its clan's or its party's
        const auto by = r.fields.value("NumberType", 0);
        const auto* party = registry().try_get<Component::Party>(entity);
        const auto clan = registry().get<Component::Guild>(entity).id;
        if ((by == team_by_party && !party) || (by == team_by_clan && clan == 0)) return false;
        if (by != team_by_party && by != team_by_clan && by != 0) return true;
        auto& info = registry().get<Component::BasicInfo>(entity);
        const auto number = by == team_by_party ? party->id : by == team_by_clan ? clan : info.id;
        info.teamId = pvp_team_base + static_cast<int32_t>(number);
        QuestWorld::team_shown_again(es, entity);
        return true;
      }
      case 30:  // skills reset
        return QuestResets::skills(registry(), entity);
      case 29:  // a script the client runs itself
      case 18:  // announcements and reward groups: nothing to follow
      case 33:
        return true;
      default:  // 023 to 028: the clan's
        return QuestClan::reward(es, entity, r.kind, r.fields);
    }
  }

};
}  // namespace

bool give(EntitySystem& es, Entity entity, const Context& ctx, Selection& sel, const QuestData::AnyReward& reward,
          std::optional<Teleport>& teleport) {
  return std::visit(Giver{es, entity, ctx, sel, teleport}, reward);
}
}  // namespace QuestEngine
