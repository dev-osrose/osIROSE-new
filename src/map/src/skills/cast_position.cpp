#include "skills/cast_position.h"

#include "combat/weight.h"
#include "components/basic_info.h"
#include "components/casting.h"
#include "components/destination.h"
#include "components/life.h"
#include "components/target.h"
#include "entity_system.h"
#include "outbox.h"
#include "skills/area.h"
#include "skills/cast_self.h"
#include "skills/casting.h"
#include "skills/control.h"
#include "skills/cooldowns.h"

#include "srv_skill_cast_position.h"

#include <cmath>

namespace SkillCast {
namespace {
// Why `entity` may not cast spot skill `row` on (x, y); empty if it may.
const char* refused(const Registry& registry, Entity entity, uint16_t slot, const GameData::Skill& row, float x,
                    float y, std::chrono::steady_clock::time_point now) {
  if (row.kind != Area::spot) return "kind";
  if (!std::isfinite(x) || !std::isfinite(y)) return "spot";
  if (Casting::is_casting(registry, entity)) return "casting";
  if (registry.get<Component::Life>(entity).hp <= 0) return "dead";
  if (!Cooldowns::ready(registry, entity, slot, row, now)) return "cooldown";
  if (held_by_state(registry, entity)) return "state";
  if (!may_use(registry, entity, row)) return "weapon";
  if (Battle::too_heavy_to_fight(registry, entity)) return "weight";
  // Payable now (Skill_ActionCondition), paid when it gets there.
  if (!can_pay(registry, entity, row)) return "cost";
  return "";
}
}  // namespace

bool cast_position_skill(EntitySystem& es, Entity entity, uint16_t skill, uint16_t slot, float x, float y,
                         std::chrono::steady_clock::time_point now) {
  auto& registry = es.registry();
  const auto* row = registry.ctx<std::shared_ptr<const GameData>>()->skill(skill);
  const char* why = row ? refused(registry, entity, slot, *row, x, y, now) : "unknown";
  if (*why) {
    log_refused(skill, slot, why);
    return false;
  }
  Cooldowns::stamp(registry, entity, slot, *row, now);
  // An attack stops; over another skill, the command before is that skill
  // (SetCMD_Skill2POS).
  Component::Casting cast{.target = entity, .slot = slot, .skill = skill, .spot = std::pair{x, y}};
  if (const auto* attacking = registry.try_get<Component::Target>(entity);
      attacking && !registry.all_of<Component::Casting>(entity)) {
    cast.resume = attacking->target;
  }
  registry.remove<Component::Target, Component::Destination>(entity);
  registry.emplace_or_replace<Component::Casting>(entity, cast);
  Control::unmask(registry, entity);
  registry.ctx<Outbox>().send(
      Outbox::To::Nearby, entity,
      RoseCommon::Packet::SrvSkillCastPosition::create(registry.get<Component::BasicInfo>(entity).id,
                                                       static_cast<int16_t>(skill), x, y));
  return true;
}

void cast_position(EntitySystem& es, Entity entity, const RoseCommon::Packet::CliSkillCastPosition& packet) {
  const auto slot = packet.get_slot();
  if (const auto skill = skill_in(es.registry(), entity, slot)) {
    cast_position_skill(es, entity, skill, slot, packet.get_x(), packet.get_y(), std::chrono::steady_clock::now());
  }
}
}  // namespace SkillCast
