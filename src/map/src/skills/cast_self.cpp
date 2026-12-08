#include "skills/cast_self.h"

#include "combat/battle_stats.h"
#include "combat/weight.h"
#include "components/basic_info.h"
#include "components/destination.h"
#include "components/inventory.h"
#include "components/life.h"
#include "components/magic.h"
#include "components/skills.h"
#include "components/stamina.h"
#include "components/states.h"
#include "components/target.h"
#include "entity_system.h"
#include "logconsole.h"
#include "outbox.h"
#include "riding/riding.h"
#include "skills/area.h"
#include "skills/casting.h"
#include "skills/control.h"
#include "skills/summon.h"
#include "skills/cooldowns.h"
#include "skills/effects.h"
#include "skills/passives.h"

#include "srv_skill_cast_self.h"

#include <algorithm>
#include <array>
#include <optional>

namespace SkillCast {
namespace {
using RoseCommon::EquippedPosition;

constexpr uint16_t cart_hp = 97;          // AT_PATHP: what cart skills cost
constexpr uint8_t castle_gear_part = 31;  // a body of this part type is castle gear
// Ride attributes (SKILL_AVAILBLE_STATUS): on foot, on a cart, in castle gear.
constexpr uint16_t on_foot = 1, on_cart = 2, in_castle_gear = 4;

const RoseCommon::ItemDef* worn(const Registry& registry, Entity entity, size_t slot) {
  const auto* inventory = registry.try_get<Component::Inventory>(entity);
  if (!inventory) return nullptr;
  const auto item = inventory->items[slot];
  if (item == entt::null || !registry.valid(item)) return nullptr;
  return registry.try_get<RoseCommon::ItemDef>(item);
}

// The weapon in either hand is one the skill allows (any, if it lists none).
bool weapon_allows(const Registry& registry, Entity entity, const GameData::Skill& row) {
  if (row.weapons[0] == 0) return true;
  return std::ranges::any_of(std::array{EquippedPosition::WEAPON_R, EquippedPosition::WEAPON_L}, [&](auto slot) {
    const auto* def = worn(registry, entity, slot);
    return def && std::ranges::find(row.weapons, def->subtype) != row.weapons.end();
  });
}

uint16_t ride_attribute(const Registry& registry, Entity entity) {
  if (!Riding::riding(registry, entity)) return on_foot;
  const auto body = Riding::part(registry, entity, Riding::BODY);
  const auto* def = body == entt::null ? nullptr : registry.try_get<RoseCommon::ItemDef>(body);
  return def && def->part_type == castle_gear_part ? in_castle_gear : on_cart;
}

struct Cost {
  int32_t hp = 0, mp = 0, stamina = 0;
};

// What the skill costs `entity`, if all of it can be paid.
std::optional<Cost> cost_of(const Registry& registry, Entity entity, const GameData::Skill& row) {
  const auto save = Passive::bonus(registry, entity, Passive::At::SAVE_MP, 100);
  Cost cost;
  for (const auto& [ability, value] : row.costs) {
    if (ability == 0 || value <= 0) continue;
    switch (ability) {
      case Battle::At::HP: cost.hp += value; break;
      case Battle::At::MP: cost.mp += value * std::max(100 - save, 0) / 100; break;
      case Battle::At::STAMINA: cost.stamina += value; break;
      // The C++ server keeps no cart health (always what its parts
      // give): payable while that is more, and nothing is taken.
      case cart_hp:
        if (Riding::cart_max_hp(registry, entity) <= value) return std::nullopt;
        break;
      default: return std::nullopt;
    }
  }
  const auto* stamina = registry.try_get<Component::Stamina>(entity);
  if ((cost.hp > 0 && registry.get<Component::Life>(entity).hp <= cost.hp) ||
      registry.get<Component::Magic>(entity).mp < cost.mp ||
      (cost.stamina > 0 && (!stamina || stamina->stamina < cost.stamina))) {
    return std::nullopt;
  }
  return cost;
}

// Why `entity` may not cast self skill `row` now; empty if it may.
const char* refused(Registry& registry, Entity entity, uint16_t slot, const GameData::Skill& row,
                    std::chrono::steady_clock::time_point now) {
  using Skill = GameData::Skill;
  if (row.kind != Skill::self_duration && row.kind != Skill::self_instant && row.kind != Skill::self_state &&
      row.kind != Area::around_self && row.kind != Summon::kind) {
    return "kind";
  }
  if (Casting::is_casting(registry, entity)) return "casting";
  if (registry.get<Component::Life>(entity).hp <= 0) return "dead";
  if (!Cooldowns::ready(registry, entity, slot, row, now)) return "cooldown";
  if (held_by_state(registry, entity)) return "state";
  if (!may_use(registry, entity, row)) return "weapon";
  if (Battle::too_heavy_to_fight(registry, entity)) return "weight";
  if (!pay(registry, entity, row)) return "cost";
  return "";
}
}  // namespace

uint16_t skill_in(const Registry& registry, Entity entity, size_t slot) {
  const auto* skills = registry.try_get<Component::Skills>(entity);
  if (!skills || slot >= skills->skills.size()) return 0;
  return static_cast<uint16_t>(skills->skills[slot].get_id());
}

bool held_by_state(const Registry& registry, Entity entity) {
  const auto* states = registry.try_get<Component::States>(entity);
  if (!states) return false;
  using namespace Effects::Kind;
  return states->by_kind.contains(DUMB) || states->by_kind.contains(SLEEP) || states->by_kind.contains(FAINTING);
}

void log_refused(uint16_t skill, uint16_t slot, const char* why) {
  auto logger = Core::CLog::GetLogger(Core::log_type::GENERAL).lock();
  if (logger) logger->debug("skill {} from slot {} refused: {}", skill, slot, why);
}

bool may_use(const Registry& registry, Entity entity, const GameData::Skill& row) {
  if (!weapon_allows(registry, entity, row)) return false;
  if (row.ride_status != 0 && (ride_attribute(registry, entity) & row.ride_status) == 0) return false;
  // From a cart only with arms mounted, and never a spot.
  return !Riding::riding(registry, entity) ||
         (row.ride_status >= on_cart && Riding::part(registry, entity, Riding::ARMS) != entt::null &&
          row.kind != Area::spot);
}

bool can_pay(const Registry& registry, Entity entity, const GameData::Skill& row) {
  return cost_of(registry, entity, row).has_value();
}

bool pay(Registry& registry, Entity entity, const GameData::Skill& row) {
  const auto cost = cost_of(registry, entity, row);
  if (!cost) return false;
  registry.get<Component::Life>(entity).hp -= cost->hp;
  registry.get<Component::Magic>(entity).mp -= cost->mp;
  if (auto* stamina = registry.try_get<Component::Stamina>(entity)) {
    stamina->stamina = static_cast<uint16_t>(stamina->stamina - cost->stamina);
  }
  return true;
}

bool cast_self_skill(EntitySystem& es, Entity entity, uint16_t skill, uint16_t slot,
                     std::chrono::steady_clock::time_point now) {
  auto& registry = es.registry();
  const auto* row = registry.ctx<std::shared_ptr<const GameData>>()->skill(skill);
  const char* why = !row                              ? "unknown"
                    : !Summon::room_for(es, entity, *row) ? "summons"
                                                          : refused(registry, entity, slot, *row, now);
  if (*why) {
    log_refused(skill, slot, why);
    return false;
  }
  Cooldowns::stamp(registry, entity, slot, *row, now);
  // A self skill stops an attack or a walk (SetCMD_Skill2SELF); it may go
  // back to them after.
  Component::Casting cast{.target = entity, .slot = slot, .skill = skill};
  if (const auto* target = registry.try_get<Component::Target>(entity)) {
    cast.resume = target->target;
  } else if (const auto* walk = registry.try_get<Component::Destination>(entity)) {
    cast.walk_to = std::pair{walk->x, walk->y};
  }
  registry.remove<Component::Target, Component::Destination>(entity);
  Control::unmask(registry, entity);
  registry.ctx<Outbox>().send(
      Outbox::To::Nearby, entity,
      RoseCommon::Packet::SrvSkillCastSelf::create(registry.get<Component::BasicInfo>(entity).id,
                                                   static_cast<int16_t>(skill)));
  Casting::cast_for(es, entity, cast, now);
  return true;
}

void cast_self(EntitySystem& es, Entity entity, const RoseCommon::Packet::CliSkillCastSelf& packet) {
  const auto slot = packet.get_slot();
  if (const auto skill = skill_in(es.registry(), entity, slot)) {
    cast_self_skill(es, entity, skill, slot, std::chrono::steady_clock::now());
  }
}
}  // namespace SkillCast
