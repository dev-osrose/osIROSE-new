#include "combat/battle_stats.h"

#include "components/basic_info.h"
#include "components/computed_values.h"
#include "components/inventory.h"
#include "components/level.h"
#include "components/life.h"
#include "components/magic.h"
#include "components/stats.h"
#include "dataconsts.h"
#include "gear.h"
#include "skills/effects.h"
#include "skills/passives.h"

#include <algorithm>
#include <cmath>

using namespace RoseCommon;

namespace Battle {
namespace {
// Second jobs get a flat bonus on top of everything (__APPLY_2ND_JOB).
constexpr int32_t second_job_attack = 30;
constexpr int32_t second_job_defence = 25;
constexpr int32_t second_job_resistance = 20;
constexpr int32_t second_job_hp = 300;

bool second_job(uint16_t job) {
  switch (job) {
    case CLASS_SOLDIER_121:
    case CLASS_SOLDIER_122:
    case CLASS_MAGICIAN_221:
    case CLASS_MAGICIAN_222:
    case CLASS_MIXER_321:
    case CLASS_MIXER_322:
    case CLASS_MERCHANT_421:
    case CLASS_MERCHANT_422:
      return true;
    default:
      return false;
  }
}

// The client keeps these in a short.
int32_t as_short(float value) { return static_cast<int16_t>(std::clamp(value, -32768.f, 32767.f)); }

// Cal_ATTACK: the formula depends on the kind of weapon in the right hand.
int32_t attack(const Base& b, const Gear& gear) {
  using namespace Weapon;
  if (gear.riding) return cart_attack(b, gear);
  const uint16_t kind = gear.weapon ? gear.weapon.def->subtype : 0;
  const float power = gear.weapon.working() ? gear.weapon.def->atk + static_cast<float>(gear.weapon_grade.attack) : 0.f;
  const float ammo = gear.ammo_quality;
  float value = 0;
  if (kind == ItemSubType::BOW || kind == ItemSubType::XBOW) {
    value = (b.dex * 0.52f + b.str * 0.1f + b.level * 0.1f + ammo * 0.5f) +
            power * (b.dex * 0.04f + b.sense * 0.03f + 29.f) / 30.f;
  } else if (kind == ItemSubType::GUN || kind == dual_guns) {
    value = (b.dex * 0.3f + b.con * 0.47f + b.level * 0.1f + ammo * 0.8f) +
            power * (b.con * 0.04f + b.sense * 0.05f + 29.f) / 30.f;
  } else if (kind == ItemSubType::LAUNCHER) {
    value = (b.str * 0.32f + b.con * 0.45f + b.level * 0.1f + ammo * 0.8f) +
            power * (b.con * 0.04f + b.sense * 0.05f + 29.f) / 30.f;
  } else if (between(kind, ItemSubType::ONEH_SWORD, melee_last)) {
    value = (b.str * 0.75f + b.level * 0.2f) + power * (b.str * 0.05f + 29.f) / 30.f;
  } else if (kind == ItemSubType::STAFF) {
    value = (b.str * 0.4f + b.int_ * 0.4f + b.level * 0.2f) + power * (b.int_ * 0.05f + 29.f) / 30.f;
  } else if (between(kind, magic_first, magic_last)) {
    value = (b.int_ * 0.6f + b.level * 0.2f) + power * (b.sense * 0.1f + 26.f) / 27.f;
  } else if (kind == ItemSubType::DUAL_WIELD) {
    value = (b.str * 0.63f + b.dex * 0.45f + b.level * 0.2f) + power * (b.dex * 0.05f + 25.f) / 26.f;
  } else if (between(kind, katar_first, katar_last)) {
    value = (b.str * 0.42f + b.dex * 0.55f + b.level * 0.2f) + power * (b.dex * 0.05f + 20.f) / 21.f;
  } else if (kind <= bare_hands_last) {
    value = b.str * 0.5f + b.dex * 0.3f + b.level * 0.2f;
  }
  return static_cast<int32_t>(value) + gear.add(At::ATTACK);
}

// Cal_HIT.
int32_t hit(const Base& b, const Gear& gear) {
  if (gear.riding) return cart_hit(b, gear);
  int32_t base = static_cast<int32_t>((b.con + 10.f) * 0.5f + 15.f);
  if (gear.weapon.working()) {
    base = static_cast<int32_t>((b.con + 10.f) * 0.8f) +
           static_cast<int32_t>(gear.weapon.def->quality * 0.6f + static_cast<float>(gear.weapon_grade.hit) +
                                gear.weapon.item->durability * 0.8f);
  }
  return base + gear.add(At::HIT);
}

constexpr int32_t min_buffed = 10;  // a buffed or debuffed battle stat's least

// The value of `entity`'s state of `kind`; 0 for none.
int32_t state_value(const Registry& registry, Entity entity, uint16_t kind) {
  const auto* states = registry.try_get<Component::States>(entity);
  return states ? Effects::value(*states, kind) : 0;
}

uint16_t job_of(const Registry& registry, Entity entity) { return registry.get<Component::BasicInfo>(entity).job; }
}  // namespace

Component::BattleStats player(const Registry& registry, Entity entity) {
  const auto gear = gear_of(registry, entity);
  const auto b = base_of(registry, entity, gear);
  const bool bonus = second_job(job_of(registry, entity));
  Component::BattleStats stats;
  const auto attacking = attack(b, gear);
  const auto weapon = gear.weapon ? std::optional(gear.weapon.def->subtype) : std::nullopt;
  const auto passive = Passive::At::attack_for(weapon);
  stats.attack = attacking + (passive ? Passive::bonus(registry, entity, *passive, attacking) : 0) +
                 (bonus ? second_job_attack : 0);
  stats.hit = Passive::raise(registry, entity, Passive::At::HIT, hit(b, gear));
  stats.defence = static_cast<int32_t>(static_cast<float>(gear.defence + gear.grade_defence) + (b.str + 5.f) * 0.35f +
                                       (b.level + 15.f) * 0.7f) +
                  gear.add(At::DEFENCE) + (bonus ? second_job_defence : 0);
  stats.resistance = static_cast<int32_t>(static_cast<float>(gear.resistance + gear.grade_resistance) +
                                          (b.int_ + 5.f) * 0.6f + (b.level + 15.f) * 0.8f) +
                     gear.add(At::RESISTANCE) + (bonus ? second_job_resistance : 0);
  stats.avoid = as_short((b.dex * 1.9f + b.level * 0.3f + 10.f) * 0.4f) + as_short(gear.durability * 0.3f) +
                gear.grades + gear.add(At::AVOID);
  stats.critical = static_cast<int32_t>(b.sense + (b.con + 20.f) * 0.2f) + gear.add(At::CRITICAL);
  stats.defence = Passive::raise(registry, entity, Passive::At::DEFENCE, stats.defence);
  stats.resistance = Passive::raise(registry, entity, Passive::At::RESISTANCE, stats.resistance);
  stats.avoid = Passive::raise(registry, entity, Passive::At::AVOID, stats.avoid);
  stats.critical = Passive::raise(registry, entity, Passive::At::CRITICAL, stats.critical);
  // Buffs and debuffs on top, never below 10 (CObjCHAR::Get_ATK and the like).
  if (const auto* states = registry.try_get<Component::States>(entity)) {
    using namespace Effects;
    stats.attack = adjust(*states, stats.attack, Kind::INC_ATTACK, Kind::DEC_ATTACK, min_buffed);
    stats.hit = adjust(*states, stats.hit, Kind::INC_HIT, Kind::DEC_HIT, min_buffed);
    stats.defence = adjust(*states, stats.defence, Kind::INC_DEFENCE, Kind::DEC_DEFENCE, min_buffed);
    stats.resistance = adjust(*states, stats.resistance, Kind::INC_RESISTANCE, Kind::DEC_RESISTANCE, min_buffed);
    stats.avoid = adjust(*states, stats.avoid, Kind::INC_AVOID, Kind::DEC_AVOID, min_buffed);
    stats.critical = adjust(*states, stats.critical, Kind::INC_CRITICAL, Kind::DEC_CRITICAL, min_buffed);
  }
  stats.magic = gear.weapon && gear.weapon.def->magic != 0;
  return stats;
}

Component::BattleStats monster(const MonsterRow& row) {
  Component::BattleStats stats;
  stats.attack = row.attack;
  stats.hit = row.hit;
  stats.defence = row.defence;
  stats.resistance = row.resistance;
  stats.avoid = row.avoid;
  // CObjMOB::Get_CRITICAL.
  stats.critical = static_cast<int32_t>(static_cast<float>(row.level) * 0.8f);
  stats.magic = row.magic;
  return stats;
}

// (LV + A) * sqrt(LV + M) * C + STR * 2, by job.
int32_t max_hp(const Registry& registry, Entity entity) {
  struct Factors {
    float add, root, times;
  };
  const auto job = job_of(registry, entity);
  Factors f{4.f, 26.f, 2.36f};
  switch (job) {
    case CLASS_SOLDIER_111: f = {5.f, 20.f, 3.5f}; break;
    case CLASS_SOLDIER_121: f = {5.f, 28.f, 3.5f}; break;
    case CLASS_SOLDIER_122: f = {5.f, 22.f, 3.5f}; break;
    case CLASS_MAGICIAN_211: f = {4.f, 26.f, 2.36f}; break;
    case CLASS_MAGICIAN_221: f = {5.f, 26.f, 2.37f}; break;
    case CLASS_MAGICIAN_222: f = {7.f, 26.f, 2.4f}; break;
    case CLASS_MIXER_311: f = {5.f, 20.f, 2.7f}; break;
    case CLASS_MIXER_321: f = {5.f, 23.f, 3.f}; break;
    case CLASS_MIXER_322: f = {5.f, 21.f, 2.7f}; break;
    case CLASS_MERCHANT_411:
    case CLASS_MERCHANT_421:
    case CLASS_MERCHANT_422: f = {5.f, 20.f, 2.7f}; break;
    default: break;
  }
  const auto gear = gear_of(registry, entity);
  const auto b = base_of(registry, entity, gear);
  const auto hp = as_short((b.level + f.add) * std::sqrt(b.level + f.root) * f.times + b.str * 2.f +
                           static_cast<float>(gear.add(At::MAX_HP))) +
                  (second_job(job) ? second_job_hp : 0);
  return Passive::raise(registry, entity, Passive::At::MAX_HP, hp) + state_value(registry, entity, Effects::Kind::INC_MAX_HP);
}

// (LV + A) * F + INT * 4, by job.
int32_t max_mp(const Registry& registry, Entity entity) {
  struct Factors {
    float add, times;
  };
  Factors f{4.f, 3.f};
  switch (job_of(registry, entity)) {
    case CLASS_SOLDIER_111: f = {3.f, 4.f}; break;
    case CLASS_SOLDIER_121: f = {0.f, 4.5f}; break;
    case CLASS_SOLDIER_122: f = {-6.f, 5.f}; break;
    case CLASS_MAGICIAN_211: f = {0.f, 6.f}; break;
    case CLASS_MAGICIAN_221: f = {-7.f, 7.f}; break;
    case CLASS_MAGICIAN_222: f = {-4.f, 6.5f}; break;
    case CLASS_MIXER_311:
    case CLASS_MIXER_321: f = {4.f, 4.f}; break;
    case CLASS_MIXER_322: f = {0.f, 4.5f}; break;
    case CLASS_MERCHANT_411:
    case CLASS_MERCHANT_421: f = {3.f, 4.f}; break;
    case CLASS_MERCHANT_422: f = {0.f, 4.5f}; break;
    default: break;
  }
  const auto gear = gear_of(registry, entity);
  const auto b = base_of(registry, entity, gear);
  return state_value(registry, entity, Effects::Kind::INC_MAX_MP) + Passive::raise(registry, entity, Passive::At::MAX_MP,
                        as_short((b.level + f.add) * f.times + b.int_ * 4.f) + gear.add(At::MAX_MP));
}

void refresh(Registry& registry, Entity entity) {
  using namespace Component;
  if (!registry.all_of<BasicInfo, Level, Stats, Inventory, ComputedValues, Life, Magic>(entity)) return;
  registry.emplace_or_replace<Component::BattleStats>(entity, player(registry, entity));
  auto& life = registry.get<Component::Life>(entity);
  life.maxHp = max_hp(registry, entity);
  life.hp = std::min(life.hp, life.maxHp);
  auto& magic = registry.get<Component::Magic>(entity);
  magic.maxMp = max_mp(registry, entity);
  magic.mp = std::min(magic.mp, magic.maxMp);
}

std::optional<int32_t> ability(const Registry& registry, Entity entity, uint16_t at) {
  if (at == At::LEVEL) return registry.get<Component::Level>(entity).level;
  const auto& stats = registry.get<Component::Stats>(entity);
  int32_t base = 0;
  switch (at) {
    case At::STR: base = stats.str; break;
    case At::DEX: base = stats.dex; break;
    case At::INT: base = stats.int_; break;
    case At::CON: base = stats.con; break;
    case At::CHARM: base = stats.charm; break;
    case At::SENSE: base = stats.sense; break;
    default: return std::nullopt;
  }
  return base + gear_of(registry, entity).add(at);
}

}  // namespace Battle
