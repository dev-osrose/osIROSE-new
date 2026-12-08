#include "skills/passives.h"

#include "game_data.h"

namespace Passive {
namespace {
// Basic stats, AT_STR to AT_SENSE.
constexpr uint16_t first_stat = 10, last_stat = 15;

std::pair<int32_t, int32_t> of(const Registry& registry, Entity entity, uint16_t at) {
  const auto* passives = registry.try_get<Component::Passives>(entity);
  if (!passives) return {};
  const auto it = passives->values.find(at);
  return it == passives->values.end() ? std::pair<int32_t, int32_t>{} : it->second;
}
}  // namespace

namespace At {
std::optional<uint16_t> attack_for(std::optional<uint16_t> weapon) {
  if (!weapon) return std::nullopt;
  switch (*weapon) {
    case 211:
    case 212: return ATTACK_ONE_HAND;
    case 221:
    case 222:
    case 223: return ATTACK_TWO_HAND;
    case 231: return ATTACK_BOW;
    case 232:
    case 233:
    case 253: return ATTACK_GUN;
    case 241:
    case 242: return ATTACK_STAFF_WAND;
    case 251:
    case 252: return ATTACK_KATAR_PAIR;
    case 271: return ATTACK_CROSSBOW;
    default: return std::nullopt;
  }
}

std::optional<uint16_t> speed_for(uint16_t weapon) {
  switch (weapon) {
    case 231: return SPEED_BOW;
    case 232: return SPEED_GUN;
    case 252: return SPEED_PAIR;
    default: return std::nullopt;
  }
}
}  // namespace At

Component::Passives of(const Component::Skills& skills, const GameData& data) {
  Component::Passives passives;
  // In slot order: the last to set a stat counts.
  for (const auto& skill : skills.skills) {
    const auto* row = skill.get_id() ? data.skill(skill.get_id()) : nullptr;
    if (!row || !row->is_passive()) continue;
    for (const auto& change : row->changes) {
      if (change.value == 0 && change.rate == 0) continue;
      if (change.ability >= first_stat && change.ability <= last_stat) {
        passives.values[change.ability] = {change.value, change.rate};
        break;
      }
      auto& total = passives.values[change.ability];
      total.first += change.value;
      total.second += change.rate;
    }
  }
  return passives;
}

int32_t bonus(const Registry& registry, Entity entity, uint16_t at, int32_t x) {
  const auto [value, rate] = of(registry, entity, at);
  return value + static_cast<int16_t>(static_cast<float>(x) * static_cast<float>(rate) / 100.f);
}

int32_t raise(const Registry& registry, Entity entity, uint16_t at, int32_t x) {
  return x + bonus(registry, entity, at, x);
}

float bonus_exact(const Registry& registry, Entity entity, uint16_t at, float x) {
  const auto [value, rate] = of(registry, entity, at);
  return static_cast<float>(value) + x * static_cast<float>(rate) / 100.f;
}
}  // namespace Passive
