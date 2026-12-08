#include "rules.h"

#include "components/basic_info.h"
#include "components/brain.h"
#include "components/computed_values.h"
#include "components/destination.h"
#include "components/pace.h"
#include "components/position.h"
#include "components/target.h"
#include "game_data.h"
#include "outbox.h"
#include "srv_move.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>

// Where the scripts' moves go (the original's AI_Action.cpp).
namespace Systems::Ai {
namespace {
using ::Ai::Action;
using RoseCommon::Packet::SrvMove;

// A point up to `cm` from (x, y) on each axis (`x + rand() % (2d) - d`).
std::pair<float, float> around(float x, float y, float cm, const Battle::Roll& roll) {
  const auto span = static_cast<int32_t>(cm * 2);
  if (span <= 0) return {x, y};
  const auto offset = [&] { return static_cast<float>(roll(span) - 1) - cm; };
  const float dx = offset();
  return {x + dx, y + offset()};
}

float metres(int32_t m) { return static_cast<float>(std::max(m, 0)) * cm_per_metre; }
}  // namespace

void head_for(Registry& registry, Entity me, float x, float y, bool running) {
  const auto& pos = registry.get<Component::Position>(me);
  const auto far = std::min(std::hypot(x - pos.x, y - pos.y), float{std::numeric_limits<uint16_t>::max()});
  registry.emplace_or_replace<Component::Destination>(me, x, y, int16_t{0}, static_cast<uint16_t>(far));
  if (auto* values = registry.try_get<Component::ComputedValues>(me)) {
    values->moveMode = running ? RoseCommon::MoveMode::RUN : RoseCommon::MoveMode::WALK;
    if (const auto* pace = registry.try_get<Component::Pace>(me)) values->runSpeed = running ? pace->run : pace->walk;
  }
}

void walk_to(Registry& registry, Entity me, float x, float y, bool running) {
  const auto& pos = registry.get<Component::Position>(me);
  if (registry.ctx<std::shared_ptr<const GameData>>()->walk.walkable(pos.map, x, y)) go(registry, me, x, y, running);
}

void go(Registry& registry, Entity me, float x, float y, bool running) {
  registry.remove<Component::Target>(me);
  if (auto* brain = registry.try_get<Component::Brain>(me)) brain->fleeing = false;
  head_for(registry, me, x, y, running);
  auto packet = SrvMove::create(registry.get<Component::BasicInfo>(me).id);
  packet.set_target_id(0)
      .set_distance(registry.get<Component::Destination>(me).dist)
      .set_x(x)
      .set_y(y)
      .set_z(0)
      .set_move_mode(running ? SrvMove::RUN : SrvMove::WALK);
  registry.ctx<Outbox>().send(Outbox::To::Nearby, me, std::move(packet));
}

void move(Registry& registry, Entity me, const Action& a, const Scene& scene, const Battle::Roll& roll) {
  const auto& pos = registry.get<Component::Position>(me);
  const auto* home = registry.try_get<Component::Home>(me);
  switch (a.type) {
    case Action::Type::MoveToRandomPosition: {
      const auto [x, y] = around(pos.x, pos.y, metres(std::min(a.value, max_step)), roll);
      walk_to(registry, me, x, y, a.running);
      break;
    }
    case Action::Type::MoveToRandomSpawnLocation:
    case Action::Type::RunAway: {
      if (!home) return;
      const auto [x, y] = around(home->x, home->y, metres(a.value), roll);
      walk_to(registry, me, x, y, a.running);
      // Running away is a walk of its own: hits do not turn it.
      if (a.type == Action::Type::RunAway) registry.get<Component::Brain>(me).fleeing = true;
      break;
    }
    case Action::Type::MoveToRandomPositionOfSelectedCharacter: {
      const auto* at = scene.found == entt::null ? nullptr : registry.try_get<Component::Position>(scene.found);
      if (!at) return;
      const auto [x, y] = around(at->x, at->y, 2 * cm_per_metre, roll);
      walk_to(registry, me, x, y, a.running);
      break;
    }
    case Action::Type::MoveAwayFromTarget: {
      const auto target = target_of(registry, me);
      const auto gap = target == entt::null ? std::nullopt : distance(registry, me, target);
      if (!gap) return;
      const auto& at = registry.get<Component::Position>(target);
      const float d = metres(std::min(a.value, max_step));
      const float g = std::max(*gap, 1.f);
      walk_to(registry, me, pos.x - d * (at.x - pos.x) / g, pos.y - d * (at.y - pos.y) / g, a.running);
      break;
    }
    default: break;
  }
}

}  // namespace Systems::Ai
