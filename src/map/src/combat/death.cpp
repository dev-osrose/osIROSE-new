#include "combat/death.h"

#include "components/death_penalty.h"
#include "components/level.h"
#include "components/mob.h"
#include "components/summons.h"
#include "items/shops.h"
#include "map/trade.h"

#include <algorithm>

namespace Battle {

uint64_t death_penalty(Progress& p, uint32_t percent) {
  if (p.level < death_penalty_from) return 0;
  const auto need = need_raw_exp(p.level);
  const auto penalty = static_cast<uint64_t>(static_cast<float>(need) * static_cast<float>(percent) / 100.f);
  if (p.xp >= penalty) {
    p.xp -= penalty;
    return penalty;
  }
  const auto debt = p.penalty_xp + penalty - p.xp;
  p.xp = 0;
  p.penalty_xp = std::min(debt, need / 2);
  // What the cap spared was not taken.
  return penalty - (debt - p.penalty_xp);
}

void player_killed(Registry& registry, Entity victim, Entity killer) {
  // Its summons count no more (Clear_SummonCNT); without their owner their
  // scripts end them.
  registry.remove<Component::Summons>(victim);
  Trade::end(registry, victim);
  Shops::end(registry, victim);
  auto& kept = registry.emplace_or_replace<Component::DeathPenalty>(victim);
  if (!registry.valid(killer) || !registry.all_of<Component::Mob>(killer)) return;
  auto* level = registry.try_get<Component::Level>(victim);
  if (!level) return;
  Progress p;
  p.level = level->level;
  p.xp = level->xp;
  p.penalty_xp = level->penaltyXp;
  kept.taken = death_penalty(p, death_penalty_percent);
  level->xp = p.xp;
  level->penaltyXp = p.penalty_xp;
}

}  // namespace Battle
