#include "rules.h"
#include "skills/control.h"

#include "components/brain.h"
#include "components/computed_values.h"
#include "components/destination.h"
#include "components/mob.h"
#include "components/position.h"
#include "components/target.h"
#include "teams.h"

#include <cmath>
#include <vector>

// Monsters going after what they fight (the original's
// CObjAI::Do_AttackMove).
namespace Systems::Ai {
namespace {
// One without a script: past the leash from home, it gives up and runs back.
bool strayed(Registry& registry, Entity me) {
  const auto* home = registry.try_get<Component::Home>(me);
  const auto& pos = registry.get<Component::Position>(me);
  if (!home || std::hypot(pos.x - home->x, pos.y - home->y) <= leash) return false;
  // Home is where it came from: it goes whatever the walk data says.
  go(registry, me, home->x, home->y, true);
  return true;
}
}  // namespace

void chase(Registry& registry, Clock::time_point now, const Battle::Roll& roll) {
  std::vector<Entity> fighting;
  registry.view<Component::Mob, Component::Target, Component::Position>().each(
      [&](auto entity, auto&, auto&, auto&) { fighting.push_back(entity); });
  for (const auto me : fighting) {
    if (!can_fight(registry, me) || !registry.all_of<Component::Target>(me)) continue;
    // Asleep or fainted: no chase.
    if (Control::is_stopped(registry, me)) {
      registry.remove<Component::Destination>(me);
      continue;
    }
    const auto target = target_of(registry, me);
    // Gone, dead, elsewhere, or an ally now: it gives up.
    const auto gap = target == entt::null ? std::nullopt : distance(registry, me, target);
    if (!gap || Teams::allied(registry, me, target)) {
      registry.remove<Component::Target, Component::Destination>(me);
      continue;
    }
    const auto* values = registry.try_get<Component::ComputedValues>(me);
    if (values && *gap <= values->attackRange) {
      registry.remove<Component::Destination>(me);  // stands and swings
      continue;
    }
    // The script decides each step whether to keep at it.
    if (react(registry, me, Event::AttackMove, target, 0, now, roll)) {
      const auto* still = registry.try_get<Component::Target>(me);
      if (!still || still->target != target) continue;
    } else if (strayed(registry, me)) {
      continue;
    }
    const auto& at = registry.get<Component::Position>(target);
    head_for(registry, me, at.x, at.y, true);
  }
}

}  // namespace Systems::Ai
