#include "teams.h"

#include "components/basic_info.h"
#include "components/client.h"
#include "components/invincible.h"
#include "components/mob.h"
#include "components/npc.h"
#include "pk.h"

namespace Teams {

std::optional<int32_t> team(const Registry& registry, Entity entity) {
  const auto* info = registry.try_get<Component::BasicInfo>(entity);
  const bool fights = registry.all_of<Component::Client>(entity) ||
                      (registry.all_of<Component::Mob>(entity) && !registry.all_of<Component::Npc>(entity));
  if (!info || !fights) return std::nullopt;
  return info->teamId;
}

bool allied(const Registry& registry, Entity a, Entity b) {
  // Players are allies of players without PK, and an invincible GM is out of
  // PvP.
  if (registry.all_of<Component::Client>(a) && registry.all_of<Component::Client>(b) &&
      (!Pk::on(registry) || registry.any_of<Component::Invincible>(a) || registry.any_of<Component::Invincible>(b))) {
    return true;
  }
  const auto ta = team(registry, a);
  const auto tb = team(registry, b);
  return ta && tb && allied(*ta, *tb);
}

}  // namespace Teams
