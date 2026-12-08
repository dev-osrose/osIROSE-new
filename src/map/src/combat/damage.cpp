#include "combat/damage.h"

#include "combat/battle_stats.h"
#include "components/client.h"
#include "components/states.h"
#include "components/stats.h"
#include "skills/effects.h"
#include "components/level.h"
#include "components/life.h"
#include "dataconsts.h"
#include "random.h"

#include <algorithm>

using namespace RoseCommon;

namespace Battle {
namespace {
// Below this success rate an attack misses, unless luck is great.
constexpr int32_t poor_success = 20;
constexpr int32_t lucky_enough = 94;
// A critical roll under this is critical.
constexpr int32_t critical_below = 20;
// A hit rate of this much makes the defender play its "hit" motion.
constexpr int32_t staggers_from = 10;

// Skill damage types (skill_table column 15); any other is the normal one.
constexpr uint16_t skill_weapon = 1, skill_magic = 2, skill_bare_hands = 3;
// A buffed or debuffed battle stat's least.
constexpr int32_t min_buffed = 10;
// A player's skill takes at most this share of another player's health.
constexpr float pvp_skill_share = 0.45f;

bool pvp(const Fighter& a, const Fighter& d) { return a.is_user && d.is_user; }

// `damage` with dummy damage's share (`power` percent) added.
int64_t with_dummy(int64_t damage, int32_t power) {
  if (power == 0) return damage;
  return damage + static_cast<int64_t>(static_cast<float>(damage) * static_cast<float>(power) / 100.f);
}

// (float)D_LV / A_LV: between players it scales the attack, as the original
// server (Calculation.cpp:491, 527, 582, 686, 711); the client divides
// integers, 0 on a lower level target.
float level_ratio(const Fighter& a, const Fighter& d) {
  return static_cast<float>(d.level) / static_cast<float>(std::max(a.level, 1));
}

// CCal::Get_SuccessRATE. A zero hit would divide by zero in the client too;
// here it counts as one.
int32_t success_rate(const Fighter& a, const Fighter& d, const Roll& roll) {
  const int32_t hit = std::max(a.stats.hit, 1);
  if (a.is_user && d.is_user) {
    const auto r1 = roll(100);
    // Integer division in the client, so this is 1, 2, ...
    return static_cast<int32_t>(90.f - static_cast<float>((a.stats.hit + d.stats.avoid) / hit) * 40.f +
                                static_cast<float>(r1));
  }
  if (a.is_user) {
    const auto r1 = roll(50);
    const auto r2 = roll(60);
    const auto success = static_cast<int32_t>(static_cast<float>(a.level + 10) -
                                              static_cast<float>(d.level) * 1.1f + static_cast<float>(r1));
    if (success <= 0) return 0;
    return static_cast<int32_t>(static_cast<float>(success) *
                                (static_cast<float>(a.stats.hit) * 1.1f - static_cast<float>(d.stats.avoid) * 0.93f +
                                 static_cast<float>(r2) + 5.f + static_cast<float>(a.level) * 0.2f) /
                                80.f);
  }
  const auto r1 = roll(100);
  return static_cast<int32_t>(138.f - (static_cast<float>(a.stats.hit + d.stats.avoid) / static_cast<float>(hit)) * 75.f +
                              static_cast<float>(r1));
}

// The floor, the cap and the flags, the same for both formulas.
Strike finish(const Fighter& a, const Fighter& d, float raw, bool critical, int32_t hit_rate) {
  const int64_t floor = critical ? 10 : 5;
  const float share = critical ? 0.35f : 0.25f;
  const auto value = with_dummy(static_cast<int64_t>(raw), a.dummy);
  int64_t damage = value;
  if (value < floor) {
    damage = floor;
  } else if (pvp(a, d)) {
    damage = std::min(value, static_cast<int64_t>(static_cast<float>(d.max_hp) * share));
  }
  Strike strike;
  strike.damage = static_cast<uint32_t>(std::clamp<int64_t>(damage, 0, MAX_DAMAGE));
  if (critical) strike.action |= DAMAGE_ACTION_CRITICAL;
  if (hit_rate >= staggers_from) strike.action |= DAMAGE_ACTION_HIT;
  return strike;
}

// A monster's critical roll in both formulas: CCal::Get_CriSuccessRATE of
// the original server (Calculation.cpp:467, Taiwan branch), so 19 hits in
// 100 are critical. The client's formulas, which the players' rolls follow,
// predate it and give most monsters none.
int32_t monster_critical_roll(const Roll& roll) { return roll(100); }

}  // namespace

// CCal::Get_BasicDAMAGE: weapons and fists.
Strike basic_hit(const Fighter& a, const Fighter& d, int32_t success, const Roll& roll) {
  const auto& as = a.stats;
  const auto& ds = d.stats;
  const int32_t critical_roll =
      a.is_user ? static_cast<int32_t>(28.f - ((static_cast<float>(as.critical) / 2.f + static_cast<float>(a.level)) /
                                               static_cast<float>(a.level + 8)) *
                                                  20.f) +
                      roll(100)
                : monster_critical_roll(roll);
  const int32_t hit_rate = (28 - critical_roll) * (as.attack + 20) / std::max(ds.defence + 5, 1);
  const float atk = static_cast<float>(as.attack), def = static_cast<float>(ds.defence),
              avo = static_cast<float>(ds.avoid), suc = static_cast<float>(success);
  // Between players the level ratio multiplies the attack first.
  const float power = pvp(a, d) ? atk * level_ratio(a, d) : atk;
  const bool critical = critical_roll < critical_below;
  float raw;
  if (critical) {
    raw = power * (suc * 0.05f + 29.f) * (2.4f * atk - def + 180.f) / (1.1f * def + avo * 0.3f + 50.f) / 85.f;
  } else {
    raw = power * (suc * 0.03f + 26.f) * (1.8f * atk - def + 150.f) / (1.1f * def + avo * 0.4f + 50.f) /
          (pvp(a, d) ? 126.f : 145.f);
  }
  return finish(a, d, raw, critical, hit_rate);
}

// CCal::Get_MagicDAMAGE: staves, wands and monsters that cast.
Strike magic_hit(const Fighter& a, const Fighter& d, int32_t success, const Roll& roll) {
  const auto& as = a.stats;
  const auto& ds = d.stats;
  const int32_t critical_roll = a.is_user ? (roll(100) * 3 + a.level + 30) * 16 / std::max(as.critical + 70, 1)
                                          : monster_critical_roll(roll);
  const int32_t hit_rate = (28 - critical_roll) * (as.attack + 20) / std::max(ds.resistance + 5, 1);
  const float atk = static_cast<float>(as.attack), def = static_cast<float>(ds.defence),
              res = static_cast<float>(ds.resistance), avo = static_cast<float>(ds.avoid),
              suc = static_cast<float>(success);
  const bool critical = critical_roll < critical_below;
  float raw;
  if (critical) {
    const float power = pvp(a, d) ? atk * level_ratio(a, d) : atk;
    raw = power * (suc * 0.05f + 25.f) * (2.4f * atk - def + 180.f) / (1.1f * res + avo * 0.3f + 50.f) / 90.f;
  } else {
    // The levels divided as integers here, as the original server
    // (Calculation.cpp:619, its 2005-08-12 fix of the client's D_LV - A_LV):
    // a lower level target takes the floor.
    const float power = pvp(a, d) ? atk * static_cast<float>(d.level / std::max(a.level, 1)) : atk;
    raw = power * (suc * 0.03f + 25.f) * (1.8f * atk - def + 150.f) / (1.1f * res + avo * 0.4f + 50.f) / 120.f;
  }
  return finish(a, d, raw, critical, hit_rate);
}

Roll dice() {
  return [](int32_t n) { return 1 + Core::Random::getInstance().get_uniform(0, n - 1); };
}

Fighter fighter(const Registry& registry, Entity entity) {
  Fighter f;
  f.is_user = registry.all_of<Component::Client>(entity);
  if (const auto* level = registry.try_get<Component::Level>(entity)) f.level = level->level;
  if (const auto* stats = registry.try_get<Component::BattleStats>(entity)) f.stats = *stats;
  if (const auto* life = registry.try_get<Component::Life>(entity)) f.max_hp = life->maxHp;
  if (f.is_user && registry.all_of<Component::Stats>(entity)) {
    f.intelligence = ability(registry, entity, At::INT).value_or(0);
    f.sense = ability(registry, entity, At::SENSE).value_or(0);
  } else if (!f.is_user) {
    f.intelligence = f.sense = f.level;
  }
  if (const auto* states = registry.try_get<Component::States>(entity)) {
    f.dummy = Effects::value(*states, Effects::Kind::DUMMY_DAMAGE);
    // A player's stats have their states; a monster's take them here.
    if (!f.is_user) {
      using namespace Effects;
      auto& s = f.stats;
      s.attack = adjust(*states, s.attack, Kind::INC_ATTACK, Kind::DEC_ATTACK, min_buffed);
      s.hit = adjust(*states, s.hit, Kind::INC_HIT, Kind::DEC_HIT, min_buffed);
      s.defence = adjust(*states, s.defence, Kind::INC_DEFENCE, Kind::DEC_DEFENCE, min_buffed);
      s.resistance = adjust(*states, s.resistance, Kind::INC_RESISTANCE, Kind::DEC_RESISTANCE, min_buffed);
      s.avoid = adjust(*states, s.avoid, Kind::INC_AVOID, Kind::DEC_AVOID, min_buffed);
      s.critical = adjust(*states, s.critical, Kind::INC_CRITICAL, Kind::DEC_CRITICAL, min_buffed);
    }
  }
  return f;
}

Strike strike(const Fighter& attacker, const Fighter& defender, const Roll& roll) {
  const auto success = success_rate(attacker, defender, roll);
  if (success < poor_success) {
    // A poor attempt still lands now and then, more often on weaker foes.
    const auto lucky = static_cast<int32_t>(static_cast<float>(roll(100)) +
                                            static_cast<float>(attacker.level - defender.level) * 0.6f);
    if (lucky < lucky_enough) return {};
  }
  return attacker.stats.magic ? magic_hit(attacker, defender, success, roll) : basic_hit(attacker, defender, success, roll);
}

Strike skill_strike(const Fighter& a, const Fighter& d, uint16_t damage_type, int32_t power, const Roll& roll) {
  const auto& as = a.stats;
  const auto& ds = d.stats;
  const float pow = static_cast<float>(power);
  const int32_t alv = a.level, dlv = d.level;
  const auto f = [](auto x) { return static_cast<float>(x); };
  const float ratio = pvp(a, d) ? level_ratio(a, d) : 1.f;
  int32_t damage = 0;
  switch (damage_type) {
    case skill_weapon: {
      const auto r1 = roll(60), r2 = roll(70);
      const auto success = static_cast<int32_t>(f(alv + 20 - dlv + r1) * (f(as.hit) - f(ds.avoid) * 0.6f + f(r2) + 10.f) / 110.f);
      if (success < poor_success) return {};
      damage = static_cast<int32_t>(pow / 100.f * ratio * f(as.attack) * (f(success) * 0.03f + 26.f) *
                                    (1.8f * f(as.attack) - f(ds.defence) + 150.f) /
                                    (1.1f * f(ds.defence) + f(ds.avoid) * 0.4f + 50.f) / 126.f);
      break;
    }
    case skill_magic: {
      const auto r1 = roll(50), r2 = roll(70);
      const auto success = static_cast<int32_t>(f(alv + 30 - dlv + r1) * (f(as.hit) - f(ds.avoid) * 0.56f + f(r2) + 10.f) / 110.f);
      damage = static_cast<int32_t>(pow / 100.f * ratio * f(as.attack) * (f(success) * 0.03f + 25.f) *
                                    (1.8f * f(as.attack) - f(ds.defence) + 150.f) /
                                    (1.1f * f(ds.resistance) + f(ds.avoid) * 0.4f + 50.f) / 120.f);
      break;
    }
    case skill_bare_hands: {
      const auto r1 = roll(80), r2 = roll(50);
      const auto success = static_cast<int32_t>(f(alv + 10 - dlv + r1) * (f(as.hit) - f(ds.avoid) * 0.5f + f(r2) + 50.f) / 90.f);
      if (success < 6) return {};
      const auto r3 = roll(30);
      if (success < poor_success) {
        damage = static_cast<int32_t>(f(power * (power + a.intelligence + 80)) * f(r3 + a.sense * 2 + 290) * 0.2f /
                                          (f(ds.defence) * 0.2f + f(ds.resistance) + 30.f) / f(250 + dlv - alv) + 20.f);
      } else if (pvp(a, d)) {
        damage = static_cast<int32_t>(f((35 + power) * (power + a.intelligence + 140)) * f(r3 + a.sense + 380) * 0.01f *
                                          f(400 - dlv + alv) /
                                          (f(ds.defence) * 0.5f + f(ds.resistance) * 1.2f + f(ds.avoid) * 0.4f + 20.f) /
                                          3400.f + 40.f);
      } else {
        damage = static_cast<int32_t>(f((35 + power) * (power + a.intelligence + 140)) * f(r3 + a.sense + 380) * 0.01f *
                                          f(150 - dlv + alv) /
                                          (f(ds.defence) * 0.35f + f(ds.resistance) * 1.2f + f(ds.avoid) * 0.4f + 10.f) /
                                          730.f + 20.f);
      }
      break;
    }
    default: {
      const auto r1 = roll(80), r2 = roll(50);
      const auto success = static_cast<int32_t>(f(alv + 8 - dlv + r1) * (f(as.hit) - f(ds.avoid) * 0.6f + f(r2) + 50.f) / 90.f);
      if (success < 10) return {};
      const auto r3 = f(roll(30));
      const auto cri = f(as.critical);
      if (success < poor_success) {
        damage = static_cast<int32_t>((pow + 40.f) * f(as.attack + 40) * (r3 + cri * 0.2f + 40.f) * 0.4f /
                                          (f(ds.defence) + f(ds.resistance) * 0.3f + f(ds.avoid) * 0.4f + 10.f) / 80.f + 5.f);
      } else if (pvp(a, d)) {
        damage = static_cast<int32_t>((pow + cri * 0.15f + 40.f) * f(as.attack) * (r3 + cri * 0.32f + 35.f) * 0.01f *
                                          f(350 - dlv + alv) /
                                          (f(ds.defence) + f(ds.resistance) * 0.3f + f(ds.avoid) * 0.4f + 35.f) / 400.f + 20.f);
      } else {
        damage = static_cast<int32_t>((pow + cri * 0.15f + 40.f) * f(as.attack + 70) * (r3 + cri * 0.34f + 35.f) * 0.01f *
                                          f(200 - dlv + alv) /
                                          (f(ds.defence) + f(ds.resistance) * 0.5f + f(ds.avoid) * 0.4f + 40.f) / 200.f + 20.f);
      }
      break;
    }
  }
  auto dealt = std::clamp<int64_t>(with_dummy(damage, a.dummy), 0, MAX_DAMAGE);
  // Between players, at most 45 % of the target's health.
  if (pvp(a, d)) dealt = std::min<int64_t>(dealt, static_cast<int64_t>(f(d.max_hp) * pvp_skill_share));
  Strike strike;
  strike.damage = static_cast<uint32_t>(dealt);
  // The hit motion (iHitActRATE).
  const auto rate = dealt * (roll(100) + 100) / std::max<int64_t>(ds.avoid + 40, 1) / 14;
  if (rate >= staggers_from) strike.action |= DAMAGE_ACTION_HIT;
  return strike;
}

}  // namespace Battle
