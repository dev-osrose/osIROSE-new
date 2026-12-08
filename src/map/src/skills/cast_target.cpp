#include "skills/cast_target.h"

#include "combat/weight.h"
#include "components/basic_info.h"
#include "components/casting.h"
#include "components/destination.h"
#include "components/life.h"
#include "components/position.h"
#include "components/target.h"
#include "entity_system.h"
#include "items/ammo.h"
#include "outbox.h"
#include "skills/cast_self.h"
#include "skills/casting.h"
#include "skills/control.h"
#include "skills/cooldowns.h"
#include "skills/filter.h"
#include "skills/resurrect.h"
#include "skills/skill_hit.h"

#include "teams.h"

#include "srv_skill_cast_target.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace SkillCast {
namespace {
// The kinds cast on another: weapon skills, bolts, debuffs, instant changes
// and states on a target, resurrection.
constexpr std::array<uint16_t, 6> target_kinds{SkillHit::weapon_skill, SkillHit::magic_bolt, 9,
                                               GameData::Skill::target_instant, 13, Resurrect::kind};

// Why `entity` may not cast target skill `skill` on `target`; empty if it may.
const char* refused(const Registry& registry, Entity entity, Entity target, uint16_t skill, uint16_t slot,
                    const GameData::Skill& row, std::chrono::steady_clock::time_point now) {
  if (std::ranges::find(target_kinds, row.kind) == target_kinds.end()) return "kind";
  if (Casting::is_casting(registry, entity)) return "casting";
  if (registry.get<Component::Life>(entity).hp <= 0) return "dead";
  if (!Cooldowns::ready(registry, entity, slot, row, now)) return "cooldown";
  if (held_by_state(registry, entity)) return "state";
  if (!may_use(registry, entity, row)) return "weapon";
  if (Battle::too_heavy_to_fight(registry, entity)) return "weight";
  // A weapon skill shoots one (SkillChk_ACTIVE: Chk_ShotITEM(1)).
  if (row.kind == SkillHit::weapon_skill && !Items::has_shots(registry, entity, 1)) return "shots";
  if (target == entt::null || !SkillFilter::reaches(registry, entity, target, row.target_filter)) return "target";
  // The hidden are no target for enemies (SetCMD_Skill2OBJ).
  if (Control::is_hidden(registry, target) && !Teams::allied(registry, entity, target)) return "hidden";
  // The same again is ignored; another replaces it.
  if (const auto* pending = registry.try_get<Component::Casting>(entity);
      pending && pending->target == target && pending->skill == skill) {
    return "pending";
  }
  return "";
}
}  // namespace

bool cast_target_skill(EntitySystem& es, Entity entity, uint16_t target_id, uint16_t skill, uint16_t slot,
                       std::chrono::steady_clock::time_point now) {
  auto& registry = es.registry();
  const auto* row = registry.ctx<std::shared_ptr<const GameData>>()->skill(skill);
  const auto target = es.get_entity_in_view(entity, target_id);
  const char* why = row ? refused(registry, entity, target, skill, slot, *row, now) : "unknown";
  if (*why) {
    log_refused(skill, slot, why);
    return false;
  }
  Cooldowns::stamp(registry, entity, slot, *row, now);
  // Over another skill, the command before is that skill, not an attack
  // (SetCMD_Skill2OBJ).
  Component::Casting cast{.target = target, .slot = slot, .skill = skill};
  if (const auto* attacking = registry.try_get<Component::Target>(entity);
      attacking && !registry.all_of<Component::Casting>(entity)) {
    cast.resume = attacking->target;
  }
  registry.remove<Component::Target, Component::Destination>(entity);
  registry.emplace_or_replace<Component::Casting>(entity, cast);
  Control::unmask(registry, entity);
  const auto& here = registry.get<Component::Position>(entity);
  const auto& at = registry.get<Component::Position>(target);
  const auto distance = std::min(std::hypot(here.x - at.x, here.y - at.y), 65535.f);
  registry.ctx<Outbox>().send(
      Outbox::To::Nearby, entity,
      RoseCommon::Packet::SrvSkillCastTarget::create(registry.get<Component::BasicInfo>(entity).id, target_id,
                                                     static_cast<int16_t>(skill), static_cast<uint16_t>(distance),
                                                     at.x, at.y));
  return true;
}

void cast_target(EntitySystem& es, Entity entity, const RoseCommon::Packet::CliSkillCastTarget& packet) {
  const auto slot = packet.get_slot();
  if (const auto skill = skill_in(es.registry(), entity, slot)) {
    cast_target_skill(es, entity, packet.get_target(), skill, slot, std::chrono::steady_clock::now());
  }
}
}  // namespace SkillCast
