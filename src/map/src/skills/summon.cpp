#include "skills/summon.h"

#include "combat/damage.h"
#include "components/basic_info.h"
#include "components/caller.h"
#include "components/level.h"
#include "components/life.h"
#include "components/position.h"
#include "components/states.h"
#include "components/summons.h"
#include "entity_system.h"
#include "skills/effects.h"
#include "skills/passives.h"

#include <chrono>

namespace Summon {
namespace {
// A summon's share of `owner`'s limit: its NPC row's NeedSummonCount.
std::optional<uint16_t> need_of(EntitySystem& es, const GameData::Skill& row) {
  const auto npc = es.npc_data(row.summon);
  if (!npc) return std::nullopt;
  return static_cast<uint16_t>(npc->get_need_summon_count());
}
}  // namespace

Grown grown(const Component::BattleStats& base, int32_t row_hp, int32_t skill_level, int32_t owner_level) {
  const auto s = static_cast<float>(skill_level), c = static_cast<float>(owner_level);
  const auto grow = [&](int32_t x, float a, float b, float d) {
    return static_cast<int32_t>(static_cast<float>(x) * (s + a) * (c + b) / d);
  };
  Grown g{base, static_cast<int32_t>(static_cast<float>(row_hp) * (s + 16) * (c + 85) / 2600)};
  g.stats.attack = grow(base.attack, 22, 100, 4000);
  g.stats.hit = grow(base.hit, 30, 50, 3200);
  g.stats.defence = grow(base.defence, 30, 80, 4400);
  g.stats.resistance = grow(base.resistance, 24, 90, 3600);
  g.stats.avoid = grow(base.avoid, 22, 90, 3400);
  return g;
}

bool room_for(EntitySystem& es, Entity owner, const GameData::Skill& row) {
  if (row.kind != kind) return true;
  const auto need = need_of(es, row);
  if (!need) return false;
  const auto& registry = es.registry();
  const auto* summons = registry.try_get<Component::Summons>(owner);
  const auto most = Passive::raise(registry, owner, Passive::At::SUMMONS, limit);
  return (summons ? summons->count : 0) + *need <= most;
}

void call(EntitySystem& es, Entity owner, uint16_t skill, const GameData::Skill& row) {
  auto& registry = es.registry();
  const auto need = need_of(es, row);
  if (!need) return;
  const auto& here = registry.get<Component::Position>(owner);
  const auto roll = Battle::dice();
  const auto offset = [&roll] { return static_cast<float>(roll(2 * static_cast<int32_t>(range) + 1) - 1) - range; };
  const float x = here.x + offset();
  const auto prepare = [&](Registry& r, Entity e) {
    const auto owner_level = r.get<Component::Level>(owner).level;
    const auto npc = es.npc_data(row.summon);
    const auto g = grown(r.get<Component::BattleStats>(e), npc->get_hp(), row.level, owner_level);
    r.replace<Component::BattleStats>(e, g.stats);
    r.replace<Component::Life>(e, Component::Life{g.max_hp, g.max_hp});
    r.get<Component::Level>(e).level = owner_level;
    r.get<Component::BasicInfo>(e).teamId = r.get<Component::BasicInfo>(owner).teamId;
    r.emplace<Component::Caller>(e, owner);
    r.emplace<Component::Summoned>(e, skill, *need);
    // For as long as it lives.
    Effects::apply(r.get_or_emplace<Component::States>(e), Effects::Kind::LAST_LASTING, false,
                   {life_time_status, 0, 0, std::chrono::steady_clock::time_point::max()});
  };
  if (es.spawn_mob(row.summon, here.map, x, here.y + offset(), prepare) == entt::null) return;
  registry.get_or_emplace<Component::Summons>(owner).count += *need;
}
}  // namespace Summon
