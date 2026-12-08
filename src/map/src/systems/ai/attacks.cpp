#include "rules.h"

#include "components/basic_info.h"
#include "components/client.h"
#include "components/destination.h"
#include "components/mob.h"
#include "components/position.h"
#include "components/target.h"
#include "outbox.h"
#include "srv_attack.h"
#include "teams.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <tuple>
#include <vector>

// Whom the scripts attack, and calling others in (the original's
// AI_Action.cpp).
namespace Systems::Ai {
namespace {
using ::Ai::Action;

// The living entities within `metres` of `me` on its map that `pick` takes,
// nearest first.
template <typename Pick>
std::vector<Entity> near(const Registry& registry, Entity me, int32_t metres, Pick pick) {
  const auto& here = registry.get<Component::Position>(me);
  const float range = static_cast<float>(metres) * cm_per_metre;
  std::vector<std::tuple<float, Entity>> found;
  registry.view<const Component::Position>().each([&](auto other, const auto& pos) {
    if (other == me || pos.map != here.map || !can_fight(registry, other) || !pick(other)) return;
    const float d = std::hypot(pos.x - here.x, pos.y - here.y);
    if (d <= range) found.emplace_back(d, other);
  });
  std::sort(found.begin(), found.end());
  std::vector<Entity> out;
  for (const auto& [d, e] : found) out.push_back(e);
  return out;
}

// The player within `metres` with the most of `ability` (the least with
// `least`), the nearest on a tie.
Entity by_ability(const Registry& registry, Entity me, int32_t metres, ::Ai::Ability ability, bool least) {
  Entity best = entt::null;
  int64_t value = 0;
  const auto players = near(registry, me, metres, [&](Entity other) {
    return registry.all_of<Component::Client>(other) && !Teams::allied(registry, me, other);
  });
  for (const auto other : players) {
    const auto v = Systems::Ai::ability(registry, other, ability);
    if (best == entt::null || (least ? v < value : v > value)) {
      best = other;
      value = v;
    }
  }
  return best;
}

// Monsters within `metres` of `me` that fight nothing yet, up to `count`, and
// of its kind with `kin`, join in on its target.
void call_in(Registry& registry, Entity me, int32_t metres, size_t count, bool kin) {
  const auto target = target_of(registry, me);
  if (target == entt::null) return;
  const auto kind = registry.get<Component::Mob>(me).id;
  auto helpers = near(registry, me, metres, [&](Entity other) {
    const auto* mob = registry.try_get<Component::Mob>(other);
    return mob && !registry.all_of<Component::Target>(other) && (!kin || mob->id == kind);
  });
  if (helpers.size() > count) helpers.resize(count);
  for (const auto helper : helpers) charge(registry, helper, target);
}
}  // namespace

void charge(Registry& registry, Entity me, Entity target) {
  if (target == me || !can_fight(registry, target) || target_of(registry, me) == target) return;
  const auto gap = distance(registry, me, target);
  if (!gap) return;
  registry.remove<Component::Destination>(me);
  registry.emplace_or_replace<Component::Target>(me, target);
  const auto& at = registry.get<Component::Position>(target);
  auto packet = RoseCommon::Packet::SrvAttack::create(registry.get<Component::BasicInfo>(me).id,
                                                      registry.get<Component::BasicInfo>(target).id);
  packet.set_distance(static_cast<uint16_t>(std::min(*gap, float{std::numeric_limits<uint16_t>::max()})))
      .set_x(at.x)
      .set_y(at.y)
      .set_z(0);
  registry.ctx<Outbox>().send(Outbox::To::Nearby, me, std::move(packet));
}

void attack(Registry& registry, Entity me, const Action& a, const Scene& scene) {
  switch (a.type) {
    case Action::Type::AttackNearestCharacter: charge(registry, me, scene.near); break;
    case Action::Type::AttackSelectedCharacter: charge(registry, me, scene.found); break;
    case Action::Type::AttackTargetCharacter: charge(registry, me, scene.other); break;
    case Action::Type::MoveToNearbyCharacterByAbility:
      charge(registry, me, by_ability(registry, me, a.value, a.ability, a.more));
      break;
    case Action::Type::AttackTargetUsingAlliedMonsters:
      call_in(registry, me, a.value, std::numeric_limits<size_t>::max(), true);
      break;
    case Action::Type::AttackTargetUsingNumberOfMonsters:
      call_in(registry, me, a.value, static_cast<size_t>(std::max(a.count, 0)), false);
      break;
    default: break;
  }
}

}  // namespace Systems::Ai
