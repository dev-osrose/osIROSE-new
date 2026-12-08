#include "skills/monster_cast.h"

#include "components/basic_info.h"
#include "components/casting.h"
#include "components/destination.h"
#include "components/life.h"
#include "components/position.h"
#include "components/target.h"
#include "game_data.h"
#include "outbox.h"
#include "skills/cast_self.h"
#include "skills/casting.h"
#include "skills/control.h"
#include "teams.h"

#include "srv_skill_cast_self.h"
#include "srv_skill_cast_target.h"

#include <algorithm>
#include <cmath>
#include <memory>

namespace MonsterCast {
namespace {
uint16_t id_of(const Registry& registry, Entity entity) { return registry.get<Component::BasicInfo>(entity).id; }

// SetCMD_Skill2OBJ: not on the dead, nor on the hidden unless allied; shown
// with the motion, then it walks into reach and starts as a player's cast.
void cast_on(Registry& registry, Entity me, Component::Casting cast) {
  const auto target = cast.target;
  const auto* life = registry.try_get<Component::Life>(target);
  if (!registry.valid(target) || !life || life->hp <= 0) return;
  if (Control::is_hidden(registry, target) && !Teams::allied(registry, me, target)) return;
  const auto& here = registry.get<Component::Position>(me);
  const auto& at = registry.get<Component::Position>(target);
  if (here.map != at.map) return;
  registry.remove<Component::Target, Component::Destination>(me);
  const auto distance = std::min(std::hypot(here.x - at.x, here.y - at.y), 65535.f);
  auto shown = RoseCommon::Packet::SrvSkillCastTarget::create(id_of(registry, me), id_of(registry, target),
                                                              static_cast<int16_t>(cast.skill),
                                                              static_cast<uint16_t>(distance), at.x, at.y);
  shown.add_motion(cast.motion);
  registry.ctx<Outbox>().send(Outbox::To::Nearby, me, std::move(shown));
  registry.emplace<Component::Casting>(me, cast);
}
}  // namespace

void perform(Registry& registry, Entity me, Entity target, uint16_t skill, int8_t motion,
             std::chrono::steady_clock::time_point now) {
  if (SkillCast::held_by_state(registry, me) || registry.all_of<Component::Casting>(me)) return;
  const auto* row = registry.ctx<std::shared_ptr<const GameData>>()->skill(skill);
  if (!row) return;
  Component::Casting cast{.target = target, .skill = skill, .motion = motion};
  if (const auto* attacking = registry.try_get<Component::Target>(me)) cast.resume = attacking->target;
  if (target != me) return cast_on(registry, me, cast);
  registry.remove<Component::Target, Component::Destination>(me);
  auto shown = RoseCommon::Packet::SrvSkillCastSelf::create(id_of(registry, me), static_cast<int16_t>(skill));
  shown.add_motion(motion);
  registry.ctx<Outbox>().send(Outbox::To::Nearby, me, std::move(shown));
  // It lands with the other casts, once its motion is over.
  cast.ends_at = now + std::chrono::milliseconds(Casting::casting_time(registry, me, *row, motion));
  registry.emplace<Component::Casting>(me, cast);
}
}  // namespace MonsterCast
