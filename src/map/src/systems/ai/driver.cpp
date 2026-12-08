#include "rules.h"
#include "skills/control.h"
#include "skills/effects.h"

#include "components/brain.h"
#include "components/destination.h"
#include "components/life.h"
#include "components/target.h"
#include "game_data.h"

#include <algorithm>
#include <memory>

namespace Systems::Ai {
namespace {
// The time between two Stop checks: the script's, at least a second.
Clock::duration idle(const ::Ai::Script& script) {
  return std::chrono::seconds(std::max<uint32_t>(script.idle_interval, 1));
}

bool alive(const Registry& registry, Entity entity) {
  const auto* life = registry.try_get<Component::Life>(entity);
  return life && life->hp > 0;
}
}  // namespace

const ::Ai::Script* script(const Registry& registry, Entity monster) {
  const auto* brain = registry.try_get<Component::Brain>(monster);
  if (!brain) return nullptr;
  const auto& scripts = registry.ctx<std::shared_ptr<const GameData>>()->ai;
  const auto it = scripts.find(brain->script);
  return it == scripts.end() ? nullptr : &it->second;
}

void awaken(Registry& registry, Entity monster, uint16_t id, Clock::time_point now, const Battle::Roll& roll) {
  const auto& scripts = registry.ctx<std::shared_ptr<const GameData>>()->ai;
  const auto it = scripts.find(id);
  if (it == scripts.end()) return;
  // The first Stop check comes a whole interval later, so that a new monster
  // is seen standing first.
  registry.emplace_or_replace<Component::Brain>(monster, id, std::array<int32_t, 5>{}, false, now + idle(it->second));
  react(registry, monster, Event::Created, entt::null, 0, now, roll);
}

bool react(Registry& registry, Entity monster, Event event, Entity other, int32_t damage, Clock::time_point now,
           const Battle::Roll& roll) {
  const auto* found = script(registry, monster);
  if (!found) return false;
  for (const auto& rule : found->on(event)) {
    Scene scene{other, damage, entt::null, entt::null, now, event == Event::Dead};
    const bool all = std::all_of(rule.conditions.begin(), rule.conditions.end(),
                                 [&](const auto& c) { return holds(registry, monster, c, scene, roll); });
    if (!all) continue;
    for (const auto& action : rule.actions) act(registry, monster, action, scene, roll);
    break;
  }
  return true;
}

void damaged(Registry& registry, Entity monster, Entity attacker, int32_t damage, Clock::time_point now,
             const Battle::Roll& roll) {
  const auto* found = script(registry, monster);
  if (!found) {
    // With no AI data at all, a monster turns on its attacker.
    if (registry.ctx<std::shared_ptr<const GameData>>()->ai.empty()) charge(registry, monster, attacker);
    return;
  }
  const auto& brain = registry.get<Component::Brain>(monster);
  if (brain.fleeing && registry.all_of<Component::Destination>(monster)) return;
  // Asleep, fainted or taunted, it keeps to what it is doing.
  if (Control::is_stopped(registry, monster) || Control::has_state(registry, monster, Effects::Kind::TAUNT)) return;
  // Once it is fighting, the pattern is checked only some of the time.
  if (registry.all_of<Component::Target>(monster) && static_cast<int32_t>(found->damage_rate) < percent(roll)) return;
  react(registry, monster, Event::Damaged, attacker, damage, now, roll);
}

void think(Registry& registry, Clock::time_point now, const Battle::Roll& roll) {
  std::vector<Entity> due;
  registry.view<Component::Brain>().each([&](auto entity, auto& brain) {
    if (brain.next_stop <= now && alive(registry, entity) && !Control::is_stopped(registry, entity)) {
      due.push_back(entity);
    }
  });
  for (const auto entity : due) {
    const auto* found = script(registry, entity);
    if (!found) continue;
    // A busy one (walking, fighting) is checked again an interval later.
    registry.get<Component::Brain>(entity).next_stop = now + idle(*found);
    if (registry.any_of<Component::Destination, Component::Target>(entity)) continue;
    react(registry, entity, Event::Stop, entt::null, 0, now, roll);
  }
}

}  // namespace Systems::Ai
