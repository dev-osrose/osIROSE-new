#include "quests/engine.h"

#include "components/basic_info.h"
#include "components/event_object.h"
#include "components/guild.h"
#include "components/inventory.h"
#include "components/item.h"
#include "components/party.h"
#include "components/position.h"
#include "components/quests.h"
#include "components/skills.h"
#include "game_data.h"
#include "itemdb.h"
#include "local_time.h"
#include "quests/abilities.h"
#include "quests/clan.h"
#include "quests/objects.h"
#include "quests/quest_log.h"
#include "quests/vars.h"

#include <algorithm>
#include <cmath>
#include <memory>

namespace QuestEngine {
namespace {
using namespace QuestData;

constexpr float units_per_meter = 100;
constexpr uint32_t world_day = 8640;  // ticks of 10 s
constexpr uint16_t last_worn = 11;
constexpr uint8_t quest_item = 13;
constexpr int32_t item_type_factor = 1000;

// What conditions 011 and 021 look at: the selected NPC or event object.
constexpr int64_t selected_npc = 0;
constexpr int64_t selected_event = 1;

int64_t field(const nlohmann::json& fields, const char* key) { return fields.value(key, int64_t{0}); }

bool within(std::optional<float> reach, float x, float y, float at_x, float at_y) {
  return !reach || std::hypot(x - at_x, y - at_y) <= *reach;
}

struct Checker {
  const Registry& registry;
  Entity entity;
  const Context& ctx;
  Selection& sel;

  const Component::Quests& quests() const { return registry.get<Component::Quests>(entity); }
  const Component::Position& position() const { return registry.get<Component::Position>(entity); }

  const RoseCommon::ItemDef* def_of(Entity item) const {
    return registry.valid(item) ? registry.try_get<RoseCommon::ItemDef>(item) : nullptr;
  }

  const Npc* selected() const {
    if (!sel.npc) return nullptr;
    const auto at = std::ranges::find(ctx.npcs, *sel.npc, &Npc::id);
    return at == ctx.npcs.end() ? nullptr : &*at;
  }

  // How many of an item it holds: in the bag, or in the selected quest;
  // none without a selected quest for a quest item.
  std::optional<int64_t> held(uint8_t type, uint16_t id) const {
    if (type == quest_item) {
      if (!sel.slot) return std::nullopt;
      const auto& items = quests().quests[*sel.slot].items;
      const auto at = std::ranges::find(items, id, &Component::QuestItem::id);
      return at == items.end() ? 0 : at->count;
    }
    const auto& bag = registry.get<Component::Inventory>(entity).items;
    for (size_t slot = last_worn + 1; slot < bag.size(); ++slot) {
      const auto* def = def_of(bag[slot]);
      if (!def || def->type != type || def->id != id) continue;
      return def->is_stackable ? registry.get<Component::Item>(bag[slot]).count : 1;
    }
    return 0;
  }

  bool operator()(const Condition::Quest& c) const {
    const auto slot = c.quest > 0 && c.quest <= UINT16_MAX
                          ? QuestLog::slot_of(quests(), static_cast<uint16_t>(c.quest))
                          : std::nullopt;
    if (slot) sel.slot = slot;
    return slot.has_value();
  }

  bool variables(const std::vector<Variable>& list) const {
    return std::ranges::all_of(list, [&](const Variable& v) {
      const auto actual = QuestVars::get(quests(), sel.slot, v.type, v.variable, ctx.world_time);
      return actual && QuestVars::compare(v.op, *actual, static_cast<int16_t>(v.value));
    });
  }
  bool operator()(const Condition::QuestVariables& c) const { return variables(c.variables); }
  bool operator()(const Condition::Variables& c) const { return variables(c.variables); }

  bool operator()(const Condition::Abilities& c) const {
    const auto& data = *registry.ctx<std::shared_ptr<const GameData>>();
    return std::ranges::all_of(c.abilities, [&](const Ability& a) {
      // A job condition is a class row that has the character's job.
      if (a.ability == QuestAbilities::job) {
        return a.value >= 0 && data.class_includes(static_cast<uint16_t>(a.value),
                                                   registry.get<Component::BasicInfo>(entity).job);
      }
      if (QuestAbilities::of_clan(a.ability) && registry.get<Component::Guild>(entity).id == 0) return false;
      return QuestVars::compare(a.op, QuestAbilities::get(registry, entity, a.ability), a.value);
    });
  }

  bool operator()(const Condition::Items& c) const {
    return std::ranges::all_of(c.items, [&](const HeldItem& wanted) {
      const auto type = wanted.item / item_type_factor;
      const auto id = static_cast<uint16_t>(wanted.item % item_type_factor);
      if (type <= 0 || type > UINT8_MAX) return false;
      if (wanted.place >= 1 && wanted.place <= last_worn) {
        // Worn in that slot (count and operator do not matter).
        const auto* def = def_of(registry.get<Component::Inventory>(entity).items[wanted.place]);
        return def && def->type == type && def->id == id;
      }
      const auto count = held(static_cast<uint8_t>(type), id);
      return count && QuestVars::compare(wanted.op, *count, std::max(wanted.count, 0));
    });
  }

  // In a party of at least that level, and leading it if asked.
  bool operator()(const Condition::Party& c) const {
    const auto* party = registry.try_get<Component::Party>(entity);
    return party && (!c.leader || party->leader == registry.get<Component::BasicInfo>(entity).charId) &&
           party->level >= c.level;
  }
  // The party's members (none: 0).
  bool operator()(const Condition::PartyCount& c) const {
    const auto* party = registry.try_get<Component::Party>(entity);
    const auto members = party ? party->members.size() : 0u;
    return members >= c.low && members <= c.high;
  }

  bool operator()(const Condition::Position& c) const {
    const auto& pos = position();
    return c.map == pos.map &&
           std::hypot(pos.x - static_cast<float>(c.x), pos.y - static_cast<float>(c.y)) <=
               static_cast<float>(c.radius) * units_per_meter;
  }

  bool operator()(const Condition::WorldTime& c) const {
    const auto now = ctx.world_time % world_day;
    return now >= c.start && now <= c.end;
  }

  bool operator()(const Condition::QuestTime& c) const {
    if (!sel.slot || quests().quests[*sel.slot].id == 0) return false;
    return QuestVars::compare(c.op, QuestVars::time_left(quests().quests[*sel.slot].expires, ctx.world_time),
                              c.time);
  }

  bool operator()(const Condition::Skill& c) const {
    // The client compares both ends with the first.
    const auto& skills = registry.get<Component::Skills>(entity).skills;
    const bool has = std::ranges::any_of(skills, [&](const auto& s) { return s.get_id() == c.low; });
    return c.op == 0 ? !has : has;
  }

  bool operator()(const Condition::Random& c) const {
    return !sel.roll || (*sel.roll >= c.low && *sel.roll <= c.high);
  }

  // A variable of the selected NPC or event object; without one, only the
  // server could have known.
  bool operator()(const Condition::ObjectVariable& c) const {
    std::optional<int16_t> actual;
    if (c.who == selected_npc && sel.npc) {
      actual = QuestObjects::npc_var(registry, *sel.npc, c.variable);
    } else if (c.who == selected_event && sel.event) {
      const auto& vars = registry.get<Component::EventObject>(ctx.events[*sel.event].entity).vars;
      actual = c.variable < vars.size() ? vars[c.variable] : 0;
    }
    if (!actual) {
      sel.server_only = true;
      return false;
    }
    return QuestVars::compare(c.op, *actual, c.value);
  }
  bool operator()(const Condition::NpcVariables& c) const {
    return QuestVars::compare(c.op, QuestObjects::npc_var(registry, c.first.npc, c.first.variable),
                              QuestObjects::npc_var(registry, c.second.npc, c.second.variable));
  }

  // Selects the event object of this map with that block and id (within
  // reach when its client asked).
  bool operator()(const Condition::Event& c) const {
    const auto& pos = position();
    const auto found = std::ranges::find_if(ctx.events, [&](const EventHere& e) {
      return c.map == pos.map && e.block_x == c.x && e.block_y == c.y && e.event_id == c.event &&
             within(ctx.reach, pos.x, pos.y, e.x, e.y);
    });
    if (found == ctx.events.end()) {
      sel.server_only = true;
      sel.event.reset();
      return false;
    }
    sel.event = static_cast<size_t>(found - ctx.events.begin());
    return true;
  }

  bool operator()(const Condition::SelectNpc& c) const {
    const auto& pos = position();
    const bool here = std::ranges::any_of(
        ctx.npcs, [&](const Npc& npc) { return npc.id == c.npc && within(ctx.reach, pos.x, pos.y, npc.x, npc.y); });
    if (here) sel.npc = c.npc;
    return here;
  }

  bool operator()(const Condition::Switch& c) const { return QuestLog::switch_on(quests(), c.number) == (c.op != 0); }

  bool operator()(const Condition::TimeOfDay& c) const {
    const auto now = Core::local_now();
    const int64_t from = c.from_hour * 60 + c.from_minute;
    const int64_t to = c.to_hour * 60 + c.to_minute;
    return (c.day == 0 || now.month_day == c.day) && now.minute >= from && now.minute <= to;
  }

  bool operator()(const Condition::Other& c) const {
    const auto& f = c.fields;
    switch (c.kind) {
      case 16:  // the map's time of day in a range (the NPC's, event object's or its own: this map's)
        return ctx.zone_time && *ctx.zone_time >= field(f, "Time") && *ctx.zone_time <= field(f, "EndTime");
      case 19: {  // a weekday and a time
        const auto now = Core::local_now();
        return now.week_day == field(f, "Day") && now.minute >= field(f, "Hour1") * 60 + field(f, "Minute1") &&
               now.minute <= field(f, "Hour2") * 60 + field(f, "Minute2");
      }
      case 20: {  // its team in a range
        const auto team = registry.get<Component::BasicInfo>(entity).teamId;
        return team >= field(f, "Low") && team <= field(f, "High");
      }
      case 21: {  // within a radius of the selected NPC or event object
        std::optional<std::pair<float, float>> at;
        if (const auto* npc = selected(); npc && field(f, "ObjectType") == selected_npc) at = {npc->x, npc->y};
        if (sel.event && field(f, "ObjectType") == selected_event) {
          at = {ctx.events[*sel.event].x, ctx.events[*sel.event].y};
        }
        const auto& pos = position();
        return at && std::hypot(pos.x - at->first, pos.y - at->second) <=
                         static_cast<float>(field(f, "Radius")) * units_per_meter;
      }
      case 22:  // the channel in a range (the original's test is inverted)
        return ctx.channel >= field(f, "X") && ctx.channel <= field(f, "Y");
      default:
        return QuestClan::condition(registry, entity, c.kind, f);
    }
  }
};
}  // namespace

bool check(const Registry& registry, Entity entity, const Context& ctx, Selection& sel,
           const QuestData::AnyCondition& condition) {
  return std::visit(Checker{registry, entity, ctx, sel}, condition);
}
}  // namespace QuestEngine
