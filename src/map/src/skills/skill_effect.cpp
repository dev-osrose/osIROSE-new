#include "skills/skill_effect.h"

#include "combat/battle_stats.h"
#include "combat/speed.h"
#include "combat/swing.h"
#include "components/life.h"
#include "components/magic.h"
#include "components/computed_values.h"
#include "components/pace.h"

#include <algorithm>
#include <functional>

namespace SkillEffect {
namespace {
using Battle::At::HP;
using Battle::At::MP;

// The ability a change works from (Get_AbilityValue): fighting stats with
// states, speeds without, the rest as quests see them.
int64_t ability_of(const Registry& registry, Entity entity, const Component::BattleStats& stats, uint16_t at) {
  namespace At = Battle::At;
  switch (at) {
    case At::ATTACK: return stats.attack;
    case At::DEFENCE: return stats.defence;
    case At::HIT: return stats.hit;
    case At::RESISTANCE: return stats.resistance;
    case At::AVOID: return stats.avoid;
    case At::CRITICAL: return stats.critical;
    case At::SPEED: return Battle::move_speed(registry, entity);  // walking or running, with states
    case At::ATTACK_SPEED: return Battle::attack_speed(registry, entity);
    case At::MAX_HP: return registry.get<Component::Life>(entity).maxHp;
    case At::MAX_MP: return registry.get<Component::Magic>(entity).maxMp;
    default: return Battle::ability(registry, entity, at).value_or(0);
  }
}

// Whether the state of status row `status` lands by the roll.
bool lands(const GameData::Skill& row, const GameData::Status& status, const Roll& roll) {
  if (row.success_ratio == 0) return true;
  if (status.kind != 0) {
    return Effects::bad_lands(row.success_ratio, roll.caster_level, roll.caster_int, roll.target_res,
                              roll.target_avoid, roll.dice);
  }
  return Effects::good_lands(row.success_ratio, roll.target_level - roll.caster_level, roll.dice);
}
}  // namespace

int32_t adjusted(int64_t ability, int32_t rate, int32_t value, int32_t caster_int) {
  const float from_rate = static_cast<float>(ability) * static_cast<float>(rate) / 100.f;
  const float from_value = static_cast<float>(value) * (static_cast<float>(caster_int) + 300.f) / 315.f;
  return static_cast<int16_t>(static_cast<int32_t>(from_rate + from_value));
}

uint8_t state_bits(const GameData::Skill& row) {
  uint8_t bits = 0;
  for (size_t i = 0; i < row.states.size(); ++i) {
    if (row.states[i] != 0) bits |= static_cast<uint8_t>(1u << i);
  }
  return bits;
}

namespace {
using Values = std::array<int32_t, 2>;

// Each slot of `row` on `target`: its state by its roll, or with none its
// instant change (`instant`, for the instant kinds). The landed bits.
uint8_t apply(Registry& registry, Entity target, uint16_t skill, const GameData::Skill& row, const Roll& roll,
              Effects::Clock::time_point now, const Values& values, const std::function<bool(size_t)>& instant) {
  const auto& data = *registry.ctx<std::shared_ptr<const GameData>>();
  const bool instants = row.kind == GameData::Skill::self_instant || row.kind == GameData::Skill::target_instant;
  auto& states = registry.get_or_emplace<Component::States>(target);
  uint8_t landed = 0;
  for (size_t i = 0; i < row.states.size(); ++i) {
    const uint8_t bit = static_cast<uint8_t>(1u << i);
    if (row.states[i] == 0) {
      if (instants && instant(i)) landed |= bit;
      continue;
    }
    const auto found = data.statuses.find(row.states[i]);
    if (found == data.statuses.end()) continue;
    const auto& status = found->second;
    if (!Effects::Kind::lasts(status.type) && !Effects::Kind::clears(status.type)) continue;
    if (!lands(row, status, roll)) continue;
    if (Effects::Kind::clears(status.type)) {
      const auto profit = [&](uint16_t s) {
        const auto it = data.statuses.find(s);
        return it == data.statuses.end() ? 2 : static_cast<int32_t>(it->second.kind);
      };
      Effects::clear(states, status.type, profit, now);
      landed |= bit;
      continue;
    }
    // Poison and the potions take the status row's own value.
    const int32_t value = status.type <= Effects::Kind::POISONED
                              ? (status.apply.empty() ? 0 : status.apply.front().second)
                              : values[i];
    const Component::State state{row.states[i], skill, value, now + std::chrono::seconds(std::max(row.duration, 0))};
    if (Effects::apply(states, status.type, status.can_duplicate, state)) landed |= bit;
  }
  return landed;
}

// Health after an instant change: never below 1 (the client's Add_HP), never
// past `max`.
int32_t add_hp(int32_t hp, int32_t amount, int32_t max) {
  return static_cast<int32_t>(std::max(std::min<int64_t>(int64_t{hp} + amount, max), int64_t{1}));
}
}  // namespace

uint8_t on_player(Registry& registry, Entity target, uint16_t skill, const GameData::Skill& row, const Roll& roll,
                  Effects::Clock::time_point now) {
  const auto stats = Battle::player(registry, target);
  Values values{};
  for (size_t i = 0; i < values.size(); ++i) {
    const auto& change = row.changes[i];
    values[i] = adjusted(ability_of(registry, target, stats, change.ability), change.rate, change.value,
                         roll.caster_int);
  }
  const auto instant = [&](size_t i) {
    if (row.changes[i].ability == HP) {
      auto& life = registry.get<Component::Life>(target);
      life.hp = add_hp(life.hp, values[i], life.maxHp);
      return true;
    }
    if (row.changes[i].ability == MP) {
      auto& magic = registry.get<Component::Magic>(target);
      magic.mp = static_cast<int32_t>(std::clamp<int64_t>(int64_t{magic.mp} + values[i], 0, std::max(magic.maxMp, 0)));
      return true;
    }
    return false;
  };
  return apply(registry, target, skill, row, roll, now, values, instant);
}

uint8_t on_monster(Registry& registry, Entity target, uint16_t skill, const GameData::Skill& row, const Roll& roll,
                   Effects::Clock::time_point now) {
  namespace At = Battle::At;
  // Its own stats, without states; speeds take the client's value (speed ×
  // rate / 100 + value, which it moves the monster by).
  const auto stats = registry.try_get<Component::BattleStats>(target);
  auto& life = registry.get<Component::Life>(target);
  const auto stat = [&](uint16_t at) -> int32_t {
    const auto* pace = registry.try_get<Component::Pace>(target);
    const auto* computed = registry.try_get<Component::ComputedValues>(target);
    switch (at) {
      case At::HP: return life.hp;
      case At::ATTACK: return stats ? stats->attack : 0;
      case At::DEFENCE: return stats ? stats->defence : 0;
      case At::HIT: return stats ? stats->hit : 0;
      case At::RESISTANCE: return stats ? stats->resistance : 0;
      case At::AVOID: return stats ? stats->avoid : 0;
      case At::CRITICAL: return stats ? stats->critical : 0;
      case At::SPEED: return pace ? pace->run : 0;
      case At::ATTACK_SPEED: return computed ? computed->atkSpeed : 0;
      default: return 0;
    }
  };
  Values values{};
  for (size_t i = 0; i < values.size(); ++i) {
    const auto& change = row.changes[i];
    values[i] = change.ability == At::SPEED || change.ability == At::ATTACK_SPEED
                    ? static_cast<int16_t>(static_cast<int32_t>(static_cast<float>(stat(change.ability)) *
                                                                    static_cast<float>(change.rate) / 100.f +
                                                                static_cast<float>(change.value)))
                    : adjusted(stat(change.ability), change.rate, change.value, roll.caster_int);
  }
  // Monsters have no mana: an MP change does nothing but counts.
  const auto instant = [&](size_t i) {
    if (row.changes[i].ability == HP) {
      life.hp = add_hp(life.hp, values[i], life.maxHp);
      return true;
    }
    return row.changes[i].ability == MP;
  };
  return apply(registry, target, skill, row, roll, now, values, instant);
}
}  // namespace SkillEffect
