#include "skills/casting.h"

#include "components/basic_info.h"
#include "components/character_graphics.h"
#include "components/client.h"
#include "components/destination.h"
#include "components/inventory.h"
#include "components/life.h"
#include "components/mob.h"
#include "components/position.h"
#include "components/target.h"
#include "combat/swing.h"
#include "outbox.h"
#include "entity_system.h"
#include "items/ammo.h"
#include "skills/area.h"
#include "skills/cast_self.h"
#include "skills/filter.h"
#include "skills/resurrect.h"
#include "skills/skill_effect.h"
#include "skills/skill_hit.h"
#include "skills/state_system.h"
#include "skills/summon.h"
#include "teams.h"

#include "srv_skill_cancel.h"
#include "srv_skill_finish.h"
#include "srv_skill_start.h"

#include <algorithm>
#include <cmath>

namespace Casting {
namespace {
using RoseCommon::Packet::SrvSkillCancel;
using RoseCommon::Packet::SrvSkillFinish;
using RoseCommon::Packet::SrvSkillStart;

constexpr int32_t full_speed = 100;  // a casting speed of 0 or less plays at 100 %

int32_t speed_of(const GameData::Skill& skill) { return skill.casting_speed > 0 ? skill.casting_speed : full_speed; }

// How long a player casts `skill`: its weapon's motion, its sex.
uint32_t player_casting_time(const Registry& registry, Entity entity, const GameData::Skill& skill) {
  const auto& data = *registry.ctx<std::shared_ptr<const GameData>>();
  uint16_t motion_type = 0;
  if (const auto* inventory = registry.try_get<Component::Inventory>(entity)) {
    const auto weapon = inventory->items[RoseCommon::EquippedPosition::WEAPON_R];
    if (weapon != entt::null && registry.valid(weapon)) {
      if (const auto* def = registry.try_get<RoseCommon::ItemDef>(weapon)) motion_type = def->motion_type;
    }
  }
  const auto* looks = registry.try_get<Component::CharacterGraphics>(entity);
  // Odd races are female.
  return casting_ms(skill, data.motions, motion_type, looks && looks->race % 2 == 1);
}

// Whether `entity` may fight `on`: alive, on a side, not its own.
bool enemy(const Registry& registry, Entity entity, Entity on) {
  if (on == entity || !registry.valid(on)) return false;
  const auto* life = registry.try_get<Component::Life>(on);
  return life && life->hp > 0 && Teams::team(registry, on) && !Teams::allied(registry, entity, on);
}

// What the caster does once the skill is used (SKILL_ACTION_MODE): attack
// (the skill's target, or for a self skill the one it was attacking), or
// walk on.
void after_skill(Registry& registry, Entity entity, const Component::Casting& cast, const GameData::Skill& row) {
  const auto on = cast.target == entity ? cast.resume : std::optional{cast.target};
  const bool attack = row.after == after_attack || (row.after == after_restore && cast.resume);
  if (attack && on && enemy(registry, entity, *on)) {
    registry.emplace_or_replace<Component::Target>(entity, *on);
    return;
  }
  if (row.after != after_restore || !cast.walk_to) return;
  const auto& pos = registry.get<Component::Position>(entity);
  const auto [x, y] = *cast.walk_to;
  const auto dist = static_cast<uint16_t>(std::min(std::hypot(pos.x - x, pos.y - y), 65535.f));
  registry.emplace_or_replace<Component::Destination>(entity, Component::Destination{x, y, 0, dist});
}

uint16_t id_of(const Registry& registry, Entity entity) { return registry.get<Component::BasicInfo>(entity).id; }

// The cast is off: those in view are told why.
void end_cast(Registry& registry, Entity entity, SrvSkillCancel::SkillCancelResult why) {
  registry.remove<Component::Casting, Component::Destination>(entity);
  registry.ctx<Outbox>().send(Outbox::To::Nearby, entity, SrvSkillCancel::create(id_of(registry, entity), why));
}

// Whether `target` is there for `caster`'s skill: on its map and passing the
// skill's filter.
bool there(const Registry& registry, Entity caster, Entity target, const GameData::Skill& row) {
  if (!registry.valid(target)) return false;
  const auto* at = registry.try_get<Component::Position>(target);
  if (!at || at->map != registry.get<Component::Position>(caster).map) return false;
  // A monster's skill goes on to any live target; its filter is for the
  // landing (Skill_IsPassFilter in Skill_ActionResult).
  if (registry.all_of<Component::Mob>(caster)) {
    const auto* life = registry.try_get<Component::Life>(target);
    return life && life->hp > 0;
  }
  return SkillFilter::reaches(registry, caster, target, row.target_filter);
}

// Where a monster's skill lands, by its type whatever it was cast on
// (Skill_START): the self kinds and 17 on or around itself, 7 around its
// target, the rest on its target.
Component::Casting monster_landing(const Registry& registry, Entity me, Component::Casting cast,
                                   const GameData::Skill& row) {
  using Skill = GameData::Skill;
  const bool self_kind = row.kind == Skill::self_duration || row.kind == Skill::self_instant ||
                         row.kind == Skill::self_state;
  if (self_kind || row.kind == Area::around_self) cast.target = me;
  if (row.kind == Area::spot && !cast.spot && registry.valid(cast.target)) {
    const auto& at = registry.get<Component::Position>(cast.target);
    cast.spot = std::pair{at.x, at.y};
  }
  return cast;
}

// The casting is over: the skill takes effect, then PAKWC_SKILL_FINISH; a
// target that went meanwhile is cancel 3. A monster's lands by its type,
// and on itself only if its filter lets it (Skill_IsPassFilter).
void land(EntitySystem& es, Entity entity, const Component::Casting& casting, Clock::time_point now) {
  auto& registry = es.registry();
  const auto* row = registry.ctx<std::shared_ptr<const GameData>>()->skill(casting.skill);
  if (!row) return;
  const bool monster = registry.all_of<Component::Mob>(entity);
  const auto cast = monster ? monster_landing(registry, entity, casting, *row) : casting;
  bool changed = false;
  if (cast.spot) {
    Area::damage_around(es, entity, cast.spot->first, cast.spot->second, cast.skill, *row, now);
  } else if (cast.target == entity && row->kind == Summon::kind) {
    Summon::call(es, entity, cast.skill, *row);
  } else if (cast.target == entity && row->kind == Area::around_self) {
    const auto& here = registry.get<Component::Position>(entity);
    Area::damage_around(es, entity, here.x, here.y, cast.skill, *row, now);
  } else if (cast.target == entity && row->scope > 0) {
    const auto& here = registry.get<Component::Position>(entity);
    changed = Area::effect_around(registry, entity, here.x, here.y, cast.skill, *row, now);
  } else if (cast.target == entity) {
    if (!monster || SkillFilter::reaches(registry, entity, entity, row->target_filter)) {
      const auto landed = SkillHit::effect_on(registry, entity, entity, cast.skill, *row, true, now);
      changed = landed & SkillEffect::state_bits(*row);
    }
  } else if (!there(registry, entity, cast.target, *row)) {
    return end_cast(registry, entity, SrvSkillCancel::TARGET_NOT_FOUND);
  } else if (row->kind == Resurrect::kind) {
    Resurrect::raise(registry, entity, cast.target, cast.skill, *row);
  } else if (!monster || SkillFilter::reaches(registry, entity, cast.target, row->target_filter)) {
    SkillHit::target_effect(es, entity, cast.target, cast.skill, *row, now);
  }
  registry.ctx<Outbox>().send(Outbox::To::Nearby, entity,
                              SrvSkillFinish::create(id_of(registry, entity), static_cast<int16_t>(cast.skill)));
  if (changed) Effects::stats_changed(registry, entity);
  after_skill(registry, entity, cast, *row);
}

// A pending target or spot skill: its caster walks into range, then pays
// and starts (PAKWC_SKILL_START, for target skills only); a target gone is
// cancel 2, a cost it cannot pay or a shot it does not have cancel 1.
void go_on(EntitySystem& es, Entity entity, const Component::Casting& cast, const GameData::Skill& row,
           Clock::time_point now) {
  auto& registry = es.registry();
  if (!cast.spot && !there(registry, entity, cast.target, row)) {
    return end_cast(registry, entity, SrvSkillCancel::NEED_TARGET);
  }
  const auto& here = registry.get<Component::Position>(entity);
  const auto& at = registry.get<Component::Position>(cast.target);  // a spot skill's caster
  const auto [x, y] = cast.spot.value_or(std::pair{at.x, at.y});
  const float range = row.range > 0 ? static_cast<float>(row.range) : Battle::attack_range(registry, entity);
  const float dist = std::hypot(here.x - x, here.y - y);
  if (dist > range) {
    registry.emplace_or_replace<Component::Destination>(
        entity, Component::Destination{x, y, 0, static_cast<uint16_t>(std::min(dist, 65535.f))});
    return;
  }
  registry.remove<Component::Destination>(entity);
  // A weapon skill takes its shot when it starts (SkillUse_ABILITY); a
  // monster pays nothing.
  const bool player = registry.all_of<Component::Client>(entity);
  if (player && (!SkillCast::pay(registry, entity, row) ||
                 (row.kind == SkillHit::weapon_skill && !Items::use_shots(registry, entity, 1)))) {
    return end_cast(registry, entity, SrvSkillCancel::NEED_ABILITY);
  }
  if (!cast.spot) {
    registry.ctx<Outbox>().send(Outbox::To::Nearby, entity, SrvSkillStart::create(id_of(registry, entity)));
  }
  cast_for(es, entity, cast, now);
}
}  // namespace

uint32_t casting_ms(const GameData::Skill& skill, const GameData::Motions& motions, uint16_t motion_type,
                    bool female) {
  if (skill.casting_motion == 0) return 0;
  const auto speed = speed_of(skill);
  const auto casting = motions.avatar_motion(skill.casting_motion, motion_type, female);
  if (!casting) return 0;
  auto ms = casting->length_ms(speed).value_or(0);
  if (skill.casting_repeats > 0) {
    if (auto repeat = motions.avatar_motion(skill.casting_repeat, motion_type, female)) {
      repeat->frame_count *= skill.casting_repeats;
      ms += repeat->length_ms(speed).value_or(0);
    }
  }
  return ms;
}

uint32_t casting_time(const Registry& registry, Entity entity, const GameData::Skill& skill, int8_t motion) {
  const auto* mob = registry.try_get<Component::Mob>(entity);
  if (!mob) return player_casting_time(registry, entity, skill);
  // No casting motion for 0 or less (GetANI_Casting).
  if (motion <= 0) return 0;
  const auto timing = registry.ctx<std::shared_ptr<const GameData>>()->motions.npc_motion(mob->id, motion);
  return timing ? timing->length_ms(speed_of(skill)).value_or(0) : 0;
}

bool is_casting(const Registry& registry, Entity entity) {
  const auto* cast = registry.try_get<Component::Casting>(entity);
  return cast && cast->ends_at;
}

bool is_pending(const Registry& registry, Entity entity) {
  const auto* cast = registry.try_get<Component::Casting>(entity);
  return cast && !cast->ends_at;
}

void cast_for(EntitySystem& es, Entity entity, Component::Casting cast, Clock::time_point now) {
  auto& registry = es.registry();
  const auto* row = registry.ctx<std::shared_ptr<const GameData>>()->skill(cast.skill);
  if (!row) return;
  const auto ms = casting_time(registry, entity, *row, cast.motion);
  if (ms == 0) {
    registry.remove<Component::Casting>(entity);
    return land(es, entity, cast, now);
  }
  cast.ends_at = now + std::chrono::milliseconds(ms);
  registry.emplace_or_replace<Component::Casting>(entity, cast);
}

void update(EntitySystem& es, Clock::time_point now) {
  auto& registry = es.registry();
  const auto& data = *registry.ctx<std::shared_ptr<const GameData>>();
  std::vector<std::pair<Entity, Component::Casting>> casts;
  registry.view<Component::Casting>().each(
      [&](Entity entity, const Component::Casting& cast) { casts.emplace_back(entity, cast); });
  for (const auto& [entity, cast] : casts) {
    const auto* row = data.skill(cast.skill);
    const auto* life = registry.try_get<Component::Life>(entity);
    // A caster that died is out of it, without a word.
    if (!row || !life || life->hp <= 0) {
      registry.remove<Component::Casting>(entity);
    } else if (!cast.ends_at) {
      go_on(es, entity, cast, *row, now);
    } else if (now >= *cast.ends_at) {
      registry.remove<Component::Casting>(entity);
      land(es, entity, cast, now);
    }
  }
}
}  // namespace Casting
