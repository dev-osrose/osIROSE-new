#pragma once

#include "systems/ai.h"

#include <optional>

// What the AI's conditions and actions share (internal to systems/ai/).
namespace Systems::Ai {

// Metres in the scripts, centimetres on the map.
constexpr float cm_per_metre = 100.f;

// What one rule sees (the original's t_AIPARAM): the other character of the
// event, the damage, and what its scans found.
struct Scene {
  Entity other = entt::null;
  int32_t damage = 0;
  Entity found = entt::null;  // the character a scan picked
  Entity near = entt::null;   // the nearest one a scan saw
  Clock::time_point now{};
  bool dying = false;  // its Dead pattern
};

// A pick in 0..99, as the original's rand() % 100.
inline int32_t percent(const Battle::Roll& roll) { return roll(100) - 1; }

// What `me` attacks, while that one lives.
Entity target_of(const Registry& registry, Entity me);
// Its owner (Get_CALLER): the one that called it in, while that one lives
// on the same map.
Entity owner_of(const Registry& registry, Entity me);
// Distance between two entities on the same map (cm), or nothing.
std::optional<float> distance(const Registry& registry, Entity a, Entity b);
// Whether `entity` is a living player or monster.
bool can_fight(const Registry& registry, Entity entity);
// AI_Get_Ability.
int64_t ability(const Registry& registry, Entity entity, ::Ai::Ability ability);

// The longest step of a wander or a retreat (the original's AI_MAX_MOVE_DIS).
constexpr int32_t max_step = 15;

bool holds(Registry& registry, Entity me, const ::Ai::Condition& condition, Scene& scene, const Battle::Roll& roll);
void act(Registry& registry, Entity me, const ::Ai::Action& action, const Scene& scene, const Battle::Roll& roll);

// SetCMD_MOVE2D: drops its target and walks (or runs) to (x, y), which those
// near are shown; nothing where monsters may not walk. Any move ends running
// away.
void walk_to(Registry& registry, Entity me, float x, float y, bool running);
// The same wherever (x, y) is.
void go(Registry& registry, Entity me, float x, float y, bool running);
// Sets off for (x, y) at its walk or run speed, without showing it.
void head_for(Registry& registry, Entity me, float x, float y, bool running);
// The moves of the scripts.
void move(Registry& registry, Entity me, const ::Ai::Action& action, const Scene& scene, const Battle::Roll& roll);
// SetCMD_RUNnATTACK: `me` attacks `target` (unless it is already, or cannot),
// which those near are shown; the chase takes it there.
void charge(Registry& registry, Entity me, Entity target);
// The attacks of the scripts.
void attack(Registry& registry, Entity me, const ::Ai::Action& action, const Scene& scene);

}  // namespace Systems::Ai
