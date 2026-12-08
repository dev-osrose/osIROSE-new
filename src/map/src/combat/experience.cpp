#include "combat/experience.h"
#include "map/party.h"
#include "map/party_exp.h"

#include "combat/battle_stats.h"
#include "components/basic_info.h"
#include "components/combat.h"
#include "components/party.h"
#include "components/level.h"
#include "components/life.h"
#include "components/magic.h"
#include "components/position.h"
#include "components/stamina.h"
#include "entity_system.h"
#include "outbox.h"
#include "srv_levelup.h"
#include "srv_set_exp.h"

#include <algorithm>

namespace Battle {
namespace {
constexpr float world_exp = 100.f;      // the original's world rates, in percent
constexpr float world_stamina = 100.f;
constexpr float overkill = 1.15f;       // damage past 115 % of health is worth no more

Progress progress_of(const Registry& registry, Entity entity) {
  const auto& level = registry.get<Component::Level>(entity);
  const auto& info = registry.get<Component::BasicInfo>(entity);
  Progress p;
  p.level = level.level;
  p.xp = level.xp;
  p.penalty_xp = level.penaltyXp;
  p.stat_points = info.statPoints;
  p.skill_points = info.skillPoints;
  if (const auto* stamina = registry.try_get<Component::Stamina>(entity)) p.stamina = stamina->stamina;
  return p;
}

void store(Registry& registry, Entity entity, const Progress& p) {
  auto& level = registry.get<Component::Level>(entity);
  level.level = p.level;
  level.xp = p.xp;
  level.penaltyXp = p.penalty_xp;
  auto& info = registry.get<Component::BasicInfo>(entity);
  info.statPoints = p.stat_points;
  info.skillPoints = p.skill_points;
  if (auto* stamina = registry.try_get<Component::Stamina>(entity)) stamina->stamina = p.stamina;
}
}  // namespace

uint64_t need_raw_exp(uint16_t level) {
  const int64_t l = std::min(level, max_level);
  // The products are integers; the factor is a double.
  double need;
  if (l <= 15) {
    need = static_cast<double>((l + 3) * (l + 5) * (l + 10)) * 0.7;
  } else if (l <= 50) {
    need = static_cast<double>((l - 5) * (l + 2) * (l + 2)) * 2.2;
  } else if (l <= 100) {
    need = static_cast<double>((l - 5) * (l + 2) * (l - 38) * 9);
  } else if (l <= 139) {
    need = static_cast<double>((l + 27) * (l + 34) * (l + 220));
  } else {
    need = static_cast<double>((l - 15) * (l + 7) * (l - 126) * 41);
  }
  return static_cast<uint64_t>(std::max(need, 0.0));
}

uint64_t kill_exp(uint16_t attacker_level, const Fighter& monster, uint16_t give_exp, int64_t damage) {
  if (monster.max_hp <= 0) return 1;
  const float max_hp = static_cast<float>(monster.max_hp);
  if (static_cast<float>(damage) > max_hp * overkill) damage = static_cast<int64_t>(max_hp * overkill);
  const int32_t gap = attacker_level - monster.level;
  const float base = static_cast<float>((monster.level + 3) * give_exp) *
                     (static_cast<float>(damage) + max_hp / 15.f + 30.f) * world_exp / max_hp;
  float exp;
  if (gap <= 3) {
    exp = base / 370.f;
  } else if (gap <= 8) {
    exp = base / static_cast<float>(gap + 3) / 60.f;
  } else {
    exp = base / static_cast<float>(gap + 3) / 180.f;
  }
  return static_cast<uint64_t>(std::max<int64_t>(static_cast<int64_t>(exp), 1));
}

uint64_t exp_to_level(const Progress& p, uint16_t to) {
  uint64_t need = p.penalty_xp;
  for (uint16_t level = p.level; level < std::min(to, max_level); ++level) need += need_raw_exp(level);
  return need > p.xp && to > p.level ? need - p.xp : 0;
}

uint16_t gain_exp(Progress& p, uint64_t exp, const GameData& data) {
  // (exp + 100) / (level + 6) is an integer division.
  const auto stamina = static_cast<uint64_t>(static_cast<float>((exp + 100) / (p.level + 6)) * world_stamina / 80.f);
  p.stamina = static_cast<uint16_t>(std::min<uint64_t>(p.stamina + stamina, max_stamina));
  p.xp += exp;
  uint16_t levels = 0;
  uint64_t need = p.penalty_xp + need_raw_exp(p.level);
  // A level that needs nothing would never stop raising the level.
  while (need > 0 && p.xp >= need) {
    if (p.level < max_level) {
      ++p.level;
      ++levels;
    }
    p.stat_points += static_cast<uint32_t>(static_cast<int16_t>(static_cast<float>(p.level) * 0.8f)) + 10;
    p.skill_points += data.skill_points_for(p.level);
    p.xp -= need;
    p.penalty_xp = 0;
    need = need_raw_exp(p.level);
  }
  return levels;
}

void earn(EntitySystem& entitySystem, Entity entity, uint64_t exp, uint16_t source) {
  using namespace Component;
  auto& registry = entitySystem.registry();
  if (!registry.all_of<BasicInfo, Level, Life>(entity) || registry.get<Life>(entity).hp <= 0) return;  // the dead earn nothing
  auto progress = progress_of(registry, entity);
  const auto levels = gain_exp(progress, exp, entitySystem.game_data());
  store(registry, entity, progress);
  auto& outbox = registry.ctx<Outbox>();
  if (levels == 0) {
    auto told = RoseCommon::Packet::SrvSetExp::create(static_cast<int64_t>(progress.xp), static_cast<int16_t>(progress.stamina));
    told.set_source_id(source);
    outbox.send(Outbox::To::Entity, entity, std::move(told));
    return;
  }
  ::Party::level_changed(entitySystem, entity);
  // A new level brings new limits, and fills both up.
  Battle::refresh(registry, entity);
  auto& life = registry.get<Life>(entity);
  life.hp = life.maxHp;
  if (auto* magic = registry.try_get<Magic>(entity)) magic->mp = magic->maxMp;
  // Others' clients only raise the level they show.
  outbox.send(Outbox::To::Nearby, entity,
              RoseCommon::Packet::SrvLevelup::create(registry.get<BasicInfo>(entity).id, static_cast<int16_t>(progress.level),
                                                    static_cast<int64_t>(progress.xp),
                                                    static_cast<int16_t>(progress.stat_points),
                                                    static_cast<int16_t>(progress.skill_points)));
}

void share_kill_exp(EntitySystem& entitySystem, Entity monster, uint16_t give_exp) {
  auto& registry = entitySystem.registry();
  const auto* combat = registry.try_get<Component::Combat>(monster);
  if (!combat) return;
  const auto target = fighter(registry, monster);
  const auto map = registry.get<Component::Position>(monster).map;
  const auto source = registry.get<Component::BasicInfo>(monster).id;
  // A party's hitters pool what they earn, for the party to share; the
  // first of them earns it when it is not shared.
  std::vector<std::pair<Entity, uint64_t>> pooled;
  for (const auto& hit : combat->damage_log_) {
    const auto player = entitySystem.get_entity_from_id(hit.attacker_);
    const auto* at = registry.valid(player) ? registry.try_get<Component::Position>(player) : nullptr;
    // Gone, or on another map since.
    if (!at || at->map != map || !registry.all_of<Component::Level>(player)) continue;
    const auto exp = kill_exp(registry.get<Component::Level>(player).level, target, give_exp, hit.value_);
    const auto* party = registry.try_get<Component::Party>(player);
    if (!party) {
      earn(entitySystem, player, exp, source);
      continue;
    }
    const auto same = std::ranges::find_if(pooled, [&](const auto& p) {
      return registry.get<Component::Party>(p.first).id == party->id;
    });
    if (same == pooled.end()) pooled.emplace_back(player, exp);
    else same->second += exp;
  }
  for (const auto& [hitter, exp] : pooled) {
    if (!Party::share_kill(entitySystem, hitter, monster, exp)) earn(entitySystem, hitter, exp, source);
  }
}

}  // namespace Battle
