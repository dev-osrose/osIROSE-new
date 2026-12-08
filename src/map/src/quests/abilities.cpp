#include "quests/abilities.h"

#include "components/basic_info.h"
#include "components/character_graphics.h"
#include "components/faction.h"
#include "components/guild.h"
#include "components/inventory.h"
#include "components/level.h"
#include "components/life.h"
#include "components/magic.h"
#include "components/stamina.h"
#include "components/stats.h"
#include "combat/experience.h"

#include <algorithm>
#include <limits>

namespace QuestAbilities {
namespace {
constexpr int64_t max_union = 10;  // MAX_UNION_COUNT

template <typename T>
T held(int64_t value, int64_t low = 0, int64_t high = std::numeric_limits<T>::max()) {
  return static_cast<T>(std::clamp(value, low, high));
}

// Points as the packets that carry them hold them (int16).
uint32_t points(int64_t value) { return held<uint32_t>(value, 0, std::numeric_limits<int16_t>::max()); }
}  // namespace

int64_t get(const Registry& registry, Entity entity, uint16_t ability) {
  using namespace Component;
  const auto& info = registry.get<BasicInfo>(entity);
  const auto& stats = registry.get<Stats>(entity);
  const auto& looks = registry.get<CharacterGraphics>(entity);
  const auto& faction = registry.get<Faction>(entity);
  if (ability >= first_union_points && ability <= last_union_points) {
    return faction.points[ability - first_union_points];
  }
  switch (ability) {
    case sex:
      return looks.race & 1;
    case job:
      return info.job;
    case union_id:
      return faction.id;
    case face:
      return looks.face;
    case hair:
      return looks.hair;
    case str:
      return stats.str;
    case dex:
      return stats.dex;
    case intelligence:
      return stats.int_;
    case con:
      return stats.con;
    case charm:
      return stats.charm;
    case sense:
      return stats.sense;
    case hp:
      return registry.get<Life>(entity).hp;
    case mp:
      return registry.get<Magic>(entity).mp;
    case exp:
      return static_cast<int64_t>(registry.get<Level>(entity).xp);
    case level:
      return registry.get<Level>(entity).level;
    case stat_points:
      return info.statPoints;
    case pk_flag:
      return info.pkFlag;
    case team:
      return info.teamId;
    case skill_points:
      return info.skillPoints;
    case money:
      return registry.get<Inventory>(entity).zuly;
    case stamina:
      return registry.get<Stamina>(entity).stamina;
    case clan_score:
      return registry.get<Guild>(entity).score;
    case clan_rank:
      return registry.get<Guild>(entity).rank;
    default:
      return 0;
  }
}

bool set(Registry& registry, Entity entity, uint16_t ability, int64_t value) {
  using namespace Component;
  auto& info = registry.get<BasicInfo>(entity);
  auto& stats = registry.get<Stats>(entity);
  auto& looks = registry.get<CharacterGraphics>(entity);
  auto& faction = registry.get<Faction>(entity);
  if (ability >= first_union_points && ability <= last_union_points) {
    faction.points[ability - first_union_points] = held<uint16_t>(value, 0, std::numeric_limits<int16_t>::max());
    return true;
  }
  switch (ability) {
    case sex:
      looks.race = static_cast<uint8_t>((looks.race & ~1) | (value & 1));
      return true;
    case job:
      info.job = held<uint16_t>(value);
      return true;
    case union_id:
      faction.id = held<uint8_t>(value, 0, max_union);
      return true;
    case face:
      looks.face = held<uint8_t>(value);
      return true;
    case hair:
      looks.hair = held<uint8_t>(value);
      return true;
    case str:
      stats.str = held<uint16_t>(value);
      return true;
    case dex:
      stats.dex = held<uint16_t>(value);
      return true;
    case intelligence:
      stats.int_ = held<uint16_t>(value);
      return true;
    case con:
      stats.con = held<uint16_t>(value);
      return true;
    case charm:
      stats.charm = held<uint16_t>(value);
      return true;
    case sense:
      stats.sense = held<uint16_t>(value);
      return true;
    case hp: {
      // At least 1: a set kills nobody.
      auto& life = registry.get<Life>(entity);
      life.hp = held<int32_t>(value, 1, std::max(life.maxHp, 1));
      return true;
    }
    case mp: {
      auto& magic = registry.get<Magic>(entity);
      magic.mp = held<int32_t>(value, 0, std::max(magic.maxMp, 0));
      return true;
    }
    case stat_points:
      info.statPoints = points(value);
      return true;
    case skill_points:
      info.skillPoints = points(value);
      return true;
    case team:
      info.teamId = held<int32_t>(value, std::numeric_limits<int32_t>::min());
      return true;
    case money:
      registry.get<Inventory>(entity).zuly = std::max<int64_t>(value, 0);
      return true;
    case stamina:
      registry.get<Stamina>(entity).stamina = held<uint16_t>(value, 0, Battle::max_stamina);
      return true;
    case clan_score: {  // here until the character server says (the caller asks it)
      auto& guild = registry.get<Guild>(entity);
      if (guild.id == 0) return false;
      guild.score = held<int32_t>(value, std::numeric_limits<int32_t>::min());
      return true;
    }
    default:
      return false;
  }
}

bool of_clan(uint16_t ability) { return ability == clan_score || ability == clan_rank; }

bool feeds_limits(uint16_t ability) { return ability == job || (ability >= str && ability <= sense); }
}  // namespace QuestAbilities
