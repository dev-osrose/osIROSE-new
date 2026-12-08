#include "skills/skill_hit.h"

#include "combat/battle_stats.h"
#include "combat/combat.h"
#include "combat/damage.h"
#include "components/basic_info.h"
#include "components/client.h"
#include "components/combat.h"
#include "components/level.h"
#include "components/life.h"
#include "components/mob.h"
#include "components/position.h"
#include "entity_system.h"
#include "items/repair.h"
#include "outbox.h"
#include "skills/area.h"
#include "skills/control.h"
#include "skills/skill_effect.h"
#include "skills/state_system.h"
#include "systems/ai.h"
#include "teams.h"

#include "data_consts.h"
#include "srv_skill_damage.h"
#include "srv_skill_effect.h"

#include <algorithm>
#include <limits>

namespace SkillHit {
namespace {
uint16_t id_of(const Registry& registry, Entity entity) { return registry.get<Component::BasicInfo>(entity).id; }

// A caster's INT for the rolls and what it is told as: a player's own, a
// monster's level (CObjMOB::Get_INT).
int32_t int_of(const Registry& registry, Entity caster) {
  if (!registry.all_of<Component::Client>(caster)) return registry.get<Component::Level>(caster).level;
  return std::max(Battle::ability(registry, caster, Battle::At::INT).value_or(0), 0);
}

// A damage skill's hit (Get_SkillDAMAGE): a weapon skill shows as
// PAKWC_SKILL_DAMAGE to those in view of the target, a miss too; a bolt as
// an attack's damage. A kill goes the way of every kill; the living take the
// skill's states after.
void hit(EntitySystem& es, Entity caster, Entity target, uint16_t skill, const GameData::Skill& row,
         Clock::time_point now) {
  auto& registry = es.registry();
  // No damage between allies, nor on oneself.
  if (Teams::allied(registry, caster, target)) return;
  const auto dice = Battle::dice();
  Items::wear_weapon(registry, caster, dice);
  const auto strike =
      Battle::skill_strike(Battle::fighter(registry, caster), Battle::fighter(registry, target), row.damage_type,
                           row.power, dice);
  const bool weapon = row.kind == weapon_skill;
  if (strike.missed()) {
    if (weapon) {
      registry.ctx<Outbox>().send(Outbox::To::Nearby, target,
                                  RoseCommon::Packet::SrvSkillDamage::create(id_of(registry, target),
                                                                             id_of(registry, caster), skill, 0, 0, 0, 0));
    }
  } else {
    auto& queued = registry.get_or_emplace<Component::Combat>(target);
    queued.addDamage(id_of(registry, caster), strike.action, static_cast<int32_t>(strike.damage), weapon ? skill : 0);
    Combat::update(es, target, 0);
  }
  if (const auto* life = registry.try_get<Component::Life>(target); life && life->hp > 0) {
    if (effect_on(registry, caster, target, skill, row, false, now) & SkillEffect::state_bits(row)) {
      Effects::stats_changed(registry, target);
    }
  }
}
}  // namespace

uint16_t shown_int(const Registry& registry, Entity caster) {
  return static_cast<uint16_t>(std::min<int32_t>(int_of(registry, caster), std::numeric_limits<uint16_t>::max()));
}

uint8_t take_effect(Registry& registry, Entity caster, Entity target, uint16_t skill, const GameData::Skill& row,
                    Clock::time_point now) {
  const bool player = registry.all_of<Component::Client>(target);
  if (!player && !registry.all_of<Component::Mob>(target)) return 0;
  // A harmful skill makes a monster notice its caster.
  if (!player && row.harm) Systems::Ai::damaged(registry, target, caster, 0, Systems::Ai::Clock::now(), Battle::dice());
  const auto defender = Battle::fighter(registry, target);
  const SkillEffect::Roll roll{registry.get<Component::Level>(caster).level,
                               int_of(registry, caster),
                               defender.level,
                               defender.stats.resistance,
                               defender.stats.avoid,
                               Battle::dice()(100)};
  const auto landed = player ? SkillEffect::on_player(registry, target, skill, row, roll, now)
                             : SkillEffect::on_monster(registry, target, skill, row, roll, now);
  if (landed != 0) Control::state_landed(registry, target, caster);
  return landed;
}

uint8_t effect_on(Registry& registry, Entity caster, Entity target, uint16_t skill, const GameData::Skill& row,
                  bool always, Clock::time_point now) {
  const auto landed = take_effect(registry, caster, target, skill, row, now);
  if (landed != 0 || always) {
    registry.ctx<Outbox>().send(Outbox::To::Nearby, target,
                                RoseCommon::Packet::SrvSkillEffect::create(id_of(registry, target),
                                                                           id_of(registry, caster), skill,
                                                                           shown_int(registry, caster), landed));
  }
  return landed;
}

void area_hit(EntitySystem& es, Entity caster, Entity target, uint16_t skill, const GameData::Skill& row,
              Clock::time_point now) {
  auto& registry = es.registry();
  if (Teams::allied(registry, caster, target)) return;
  const auto strike = Battle::skill_strike(Battle::fighter(registry, caster), Battle::fighter(registry, target),
                                           row.damage_type, row.power, Battle::dice());
  // A target the damage kills takes no states; the rest ride in the damage.
  const int64_t hp = registry.get<Component::Life>(target).hp;
  const bool survives = strike.missed() || hp > static_cast<int64_t>(strike.damage);
  const auto landed = survives ? take_effect(registry, caster, target, skill, row, now) : uint8_t{0};
  if (strike.missed()) {
    // A miss with no state is not sent at all.
    if (landed != 0) {
      registry.ctx<Outbox>().send(Outbox::To::Nearby, target,
                                  RoseCommon::Packet::SrvSkillDamage::create(id_of(registry, target),
                                                                             id_of(registry, caster), skill,
                                                                             shown_int(registry, caster), landed,
                                                                             0, 0));
    }
  } else {
    auto& queued = registry.get_or_emplace<Component::Combat>(target);
    if (queued.addDamage(id_of(registry, caster), strike.action | RoseCommon::DAMAGE_ACTION_IMMEDIATE,
                         static_cast<int32_t>(strike.damage), skill)) {
      queued.damage_.back().effect_ = landed;
      queued.damage_.back().effect_int_ = shown_int(registry, caster);
    }
    Combat::update(es, target, 0);
  }
  if (landed & SkillEffect::state_bits(row)) Effects::stats_changed(registry, target);
}

void target_effect(EntitySystem& es, Entity caster, Entity target, uint16_t skill, const GameData::Skill& row,
                   Clock::time_point now) {
  if (row.kind == weapon_skill || row.kind == magic_bolt) return hit(es, caster, target, skill, row, now);
  auto& registry = es.registry();
  if (row.scope > 0) {
    const auto& at = registry.get<Component::Position>(target);
    if (Area::effect_around(registry, caster, at.x, at.y, skill, row, now)) Effects::stats_changed(registry, caster);
    return;
  }
  const auto landed = effect_on(registry, caster, target, skill, row, false, now);
  if (landed & SkillEffect::state_bits(row)) Effects::stats_changed(registry, target);
}
}  // namespace SkillHit
