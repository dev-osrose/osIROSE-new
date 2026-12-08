#include "rules.h"

#include "components/basic_info.h"
#include "components/battle_stats.h"
#include "components/brain.h"
#include "components/caller.h"
#include "components/client.h"
#include "components/level.h"
#include "components/life.h"
#include "components/mob.h"
#include "components/position.h"
#include "components/states.h"
#include "components/stats.h"
#include "components/target.h"
#include "game_data.h"
#include "local_time.h"
#include "skills/effects.h"
#include "teams.h"
#include "world_clock.h"

#include <algorithm>
#include <cmath>
#include <tuple>

// Checking a rule's conditions (the original's AI_Condition.cpp).
namespace Systems::Ai {
namespace {
using ::Ai::Condition;

// `left >= right` when `more` is false, `left <= right` when it is true.
bool compare(bool more, int64_t left, int64_t right) { return more ? left <= right : left >= right; }

std::optional<float> from_home(const Registry& registry, Entity me) {
  const auto* home = registry.try_get<Component::Home>(me);
  const auto* pos = registry.try_get<Component::Position>(me);
  if (!home || !pos) return std::nullopt;
  return std::hypot(pos->x - home->x, pos->y - home->y);
}

int64_t health_percent(const Registry& registry, Entity me) {
  const auto* life = registry.try_get<Component::Life>(me);
  return life && life->maxHp > 0 ? int64_t{life->hp} * 100 / life->maxHp : 0;
}

struct Scan {
  Entity found = entt::null;
  Entity near = entt::null;
  int32_t count = 0;
};

// The living characters within the condition's distance of `me`, allied or
// not as it asks, with `my level - theirs` in its window, nearest first:
// the one at which the count reached the condition's (unless counting them
// all), the nearest one, and how many.
Scan scan(const Registry& registry, Entity me, const Condition& c, bool count_all) {
  Scan result;
  const auto* here = registry.try_get<Component::Position>(me);
  const auto* mine = registry.try_get<Component::Level>(me);
  if (!here || !mine) return result;
  const float range = static_cast<float>(c.value) * cm_per_metre;
  std::vector<std::tuple<float, Entity>> candidates;
  registry.view<const Component::Position, const Component::Level>().each(
      [&](auto other, const auto& pos, const auto& level) {
        if (other == me || pos.map != here->map || !can_fight(registry, other)) return;
        const float d = std::hypot(pos.x - here->x, pos.y - here->y);
        if (d > range || Teams::allied(registry, me, other) != c.allied) return;
        const int32_t difference = int32_t{mine->level} - int32_t{level.level};
        if (difference < c.min_level_difference || difference > c.max_level_difference) return;
        candidates.emplace_back(d, other);
      });
  // Nearest first, and the same order whatever order they were found in.
  std::sort(candidates.begin(), candidates.end());
  for (const auto& [d, other] : candidates) {
    if (result.near == entt::null) result.near = other;
    ++result.count;
    if (!count_all && result.count >= c.count) {
      result.found = other;
      break;
    }
  }
  return result;
}

bool date_and_time(const Condition& c) {
  const auto now = Core::local_now();
  return (c.date == 0 || c.date == now.month_day) && c.from_minute <= now.minute && now.minute <= c.to_minute;
}

// F_AICOND13 (CheckMagicStatus): itself or its attack target (none: it does
// not hold) has, or has not, a good, bad or any state.
bool magic_status(const Registry& registry, Entity me, Entity target, const Condition& c) {
  const auto on = c.check_target ? target : me;
  if (on == entt::null) return false;
  const auto* states = registry.try_get<Component::States>(on);
  const auto flags = states ? Effects::flags(*states) : 0;
  const auto mask = c.status == ::Ai::MagicStatus::Good  ? Effects::good_flags()
                    : c.status == ::Ai::MagicStatus::Bad ? Effects::bad_flags()
                                                         : Effects::good_flags() | Effects::bad_flags();
  return ((flags & mask) != 0) == c.is_true;
}
}  // namespace

Entity target_of(const Registry& registry, Entity me) {
  const auto* target = registry.try_get<Component::Target>(me);
  return target && can_fight(registry, target->target) ? target->target : entt::null;
}

Entity owner_of(const Registry& registry, Entity me) {
  const auto* caller = registry.try_get<Component::Caller>(me);
  if (!caller || !can_fight(registry, caller->owner) || !distance(registry, me, caller->owner)) return entt::null;
  return caller->owner;
}

std::optional<float> distance(const Registry& registry, Entity a, Entity b) {
  const auto* pa = registry.try_get<Component::Position>(a);
  const auto* pb = registry.try_get<Component::Position>(b);
  if (!pa || !pb || pa->map != pb->map) return std::nullopt;
  return std::hypot(pa->x - pb->x, pa->y - pb->y);
}

bool can_fight(const Registry& registry, Entity entity) {
  if (!registry.valid(entity) || !registry.any_of<Component::Client, Component::Mob>(entity)) return false;
  const auto* life = registry.try_get<Component::Life>(entity);
  return life && life->hp > 0;
}

int64_t ability(const Registry& registry, Entity entity, ::Ai::Ability ability) {
  using ::Ai::Ability;
  const auto* stats = registry.try_get<Component::BattleStats>(entity);
  switch (ability) {
    case Ability::Level: {
      const auto* level = registry.try_get<Component::Level>(entity);
      return level ? level->level : 0;
    }
    case Ability::Attack: return stats ? stats->attack : 0;
    case Ability::Defense: return stats ? stats->defence : 0;
    case Ability::MagicResistance: return stats ? stats->resistance : 0;
    case Ability::Health: {
      const auto* life = registry.try_get<Component::Life>(entity);
      return life ? life->hp : 0;
    }
    case Ability::Charm: {  // monsters have none
      const auto* charm = registry.try_get<Component::Stats>(entity);
      return charm && registry.all_of<Component::Client>(entity) ? charm->charm : 0;
    }
  }
  return 0;
}

bool holds(Registry& registry, Entity me, const Condition& c, Scene& scene, const Battle::Roll& roll) {
  using T = Condition::Type;
  const auto target = target_of(registry, me);
  switch (c.type) {
    case T::CheckDamage: return scene.damage >= c.value;
    case T::SelectNearestCharacterByType: {
      const auto found = scan(registry, me, c, false);
      scene.near = found.near;
      scene.found = found.found;
      return found.found != entt::null;
    }
    case T::SelectNearestCharacterByCount: {
      const auto found = scan(registry, me, c, true);
      scene.near = found.near;
      scene.found = found.near;
      return ::Ai::holds(c.compare, found.count, c.count);
    }
    case T::CheckMoveDistance: {
      const auto far = from_home(registry, me);
      return far && *far >= static_cast<float>(c.value) * cm_per_metre;
    }
    case T::CheckTargetDistance: {
      const auto d = target == entt::null ? std::nullopt : distance(registry, me, target);
      return d && compare(c.more, static_cast<int64_t>(*d), int64_t{c.value} * 100);
    }
    case T::CheckTargetAbility:
      return target != entt::null && compare(c.more, ability(registry, target, c.ability), c.value);
    case T::CheckHealth: return compare(c.more, health_percent(registry, me), c.value);
    case T::Random: return percent(roll) < c.value;
    case T::HasTarget: return target != scene.other;
    case T::CompareAbility: {
      if (scene.other == entt::null || target == entt::null) return false;
      const auto a = ability(registry, scene.other, c.ability);
      const auto b = ability(registry, target, c.ability);
      return c.more ? a < b : a > b;
    }
    case T::CheckAbility:
      return scene.other != entt::null && target == entt::null &&
             compare(c.more, ability(registry, scene.other, c.ability), c.value);
    case T::CheckSourceAbility: return ::Ai::holds(c.compare, ability(registry, me, c.ability), c.value);
    case T::CheckVariable: {
      const auto& vars = registry.get<Component::Brain>(me).vars;
      return c.variable < vars.size() && ::Ai::holds(c.compare, vars[c.variable], c.value);
    }
    // AICOND_21: it has no owner, whatever the converter calls it.
    case T::CheckOwner: return owner_of(registry, me) == entt::null;
    case T::CheckOwnerTarget: {
      const auto owner = owner_of(registry, me);
      return owner != entt::null && target_of(registry, owner) != entt::null;
    }
    case T::CheckDistanceBetweenOwner: {
      const auto owner = owner_of(registry, me);
      const auto d = owner != entt::null ? distance(registry, me, owner) : std::nullopt;
      return d && ::Ai::holds(c.compare, static_cast<int64_t>(*d), int64_t{c.value} * 100);
    }
    case T::CheckDateAndTime: return date_and_time(c);
    case T::CheckMagicStatus: return magic_status(registry, me, target, c);
    // Day or night on its map; its map's time of day (AICOND19).
    case T::TimeOfDay: {
      const auto& data = *registry.ctx<std::shared_ptr<const GameData>>();
      return c.is_true != WorldClock::is_day(data, registry.get<Component::Position>(me).map, WorldClock::now(registry));
    }
    case T::CheckZoneTime: {
      const auto& data = *registry.ctx<std::shared_ptr<const GameData>>();
      const auto now = WorldClock::zone_time(data, registry.get<Component::Position>(me).map, WorldClock::now(registry));
      return now && static_cast<int64_t>(*now) >= c.from_minute && static_cast<int64_t>(*now) <= c.to_minute;
    }
    case T::Other: return false;
  }
  return false;
}

}  // namespace Systems::Ai
