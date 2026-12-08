#include "skills/filter.h"

#include "components/client.h"
#include "components/life.h"
#include "components/mob.h"
#include "teams.h"

namespace SkillFilter {
namespace {
// Filters (skill_table column 7).
constexpr uint16_t self = 0, party = 1, clan = 2, ally = 3, monster = 4, enemy = 5, enemy_player = 6, player = 7,
                   anyone = 8, enemy_monster = 10;
}  // namespace

bool passes(uint16_t filter, const Target& t) {
  if (filter == dead_user) return t.is_player && t.allied && !t.alive;
  if (!t.alive) return false;
  switch (filter) {
    // Without a party, only oneself.
    case party: return t.caster_in_party ? t.same_party || t.is_caster : t.is_caster;
    case self: return t.is_caster;
    case clan: return false;  // the map server knows no clans
    case ally: return t.allied;
    case monster: return t.is_monster;
    case enemy: return !t.allied;
    case enemy_player: return t.is_player && !t.allied;
    case player: return t.is_player;
    case anyone: return true;
    case enemy_monster: return t.is_monster && !t.allied;
    default: return false;
  }
}

bool reaches(const Registry& registry, Entity caster, Entity target, uint16_t filter) {
  if (!registry.valid(target) || !Teams::team(registry, caster) || !Teams::team(registry, target)) return false;
  const auto* life = registry.try_get<Component::Life>(target);
  // The map server knows no parties yet: a party skill is the caster's own.
  Target t;
  t.is_caster = caster == target;
  t.is_player = registry.all_of<Component::Client>(target);
  t.is_monster = registry.all_of<Component::Mob>(target);
  t.allied = Teams::allied(registry, caster, target);
  t.alive = life && life->hp > 0;
  return passes(filter, t);
}
}  // namespace SkillFilter
