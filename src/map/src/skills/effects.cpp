#include "skills/effects.h"

#include <algorithm>
#include <array>
#include <limits>

namespace Effects {
namespace {
constexpr std::array<uint16_t, 12> bad_kinds{Kind::POISONED,       Kind::DEC_MOVE_SPEED, Kind::DEC_ATTACK_SPEED,
                                             Kind::DEC_ATTACK,     Kind::DEC_DEFENCE,    Kind::DEC_RESISTANCE,
                                             Kind::DEC_HIT,        Kind::DEC_CRITICAL,   Kind::DEC_AVOID,
                                             Kind::DUMB,           Kind::SLEEP,          Kind::FAINTING};
constexpr std::array<uint16_t, 14> good_kinds{
    Kind::INC_MAX_HP,  Kind::INC_MAX_MP,  Kind::INC_MOVE_SPEED, Kind::INC_ATTACK_SPEED, Kind::INC_ATTACK,
    Kind::INC_DEFENCE, Kind::INC_RESISTANCE, Kind::INC_HIT,     Kind::INC_CRITICAL,     Kind::INC_AVOID,
    Kind::SHIELD_DAMAGE, Kind::DUMMY_DAMAGE, Kind::DISGUISE,    Kind::TRANSPARENT};
// The kinds shown with a value after the char packets, in order.
constexpr std::array<uint16_t, 5> with_values{Kind::INC_MAX_HP, Kind::INC_MOVE_SPEED, Kind::DEC_MOVE_SPEED,
                                              Kind::INC_ATTACK_SPEED, Kind::DEC_ATTACK_SPEED};

template <size_t N>
uint32_t flags_of(const std::array<uint16_t, N>& kinds) {
  uint32_t f = 0;
  for (const auto kind : kinds) f |= flag(kind);
  return f;
}
}  // namespace

namespace Kind {
bool lasts(uint16_t kind) { return (kind >= 1 && kind <= LAST_LASTING) || kind == TAUNT || kind == REVIVE; }
bool clears(uint16_t kind) { return kind >= CLEAR_GOOD && kind <= CLEAR_INVISIBLE; }
}  // namespace Kind

uint32_t flag(uint16_t kind) {
  if (kind >= 1 && kind <= 3) return 1u << (kind - 1);
  if (kind >= 4 && kind <= Kind::LAST_LASTING) return 1u << kind;
  if (kind == Kind::TAUNT) return 1u << 31;
  if (kind == Kind::REVIVE) return 1u << 30;
  return 0;
}

uint32_t bad_flags() { return flags_of(bad_kinds); }
uint32_t good_flags() { return flags_of(good_kinds); }

uint32_t flags(const Component::States& states) {
  uint32_t f = 0;
  for (const auto& [kind, state] : states.by_kind) f |= flag(kind);
  return f;
}

int32_t value(const Component::States& states, uint16_t kind) {
  const auto it = states.by_kind.find(kind);
  return it == states.by_kind.end() ? 0 : it->second.value;
}

bool apply(Component::States& states, uint16_t kind, bool can_stack, const Component::State& state) {
  if (const auto it = states.by_kind.find(kind); it != states.by_kind.end()) {
    if (!can_stack || state.value < it->second.value) return false;
  }
  states.by_kind[kind] = state;
  return true;
}

std::vector<uint16_t> expire(Component::States& states, Clock::time_point now) {
  std::vector<uint16_t> ended;
  std::erase_if(states.by_kind, [&](const auto& entry) {
    if (now < entry.second.ends_at) return false;
    ended.push_back(entry.first);
    return true;
  });
  return ended;
}

std::pair<uint32_t, std::vector<int16_t>> shown(const Component::States& states) {
  std::vector<int16_t> values;
  for (const auto kind : with_values) {
    const auto it = states.by_kind.find(kind);
    if (it == states.by_kind.end()) continue;
    values.push_back(static_cast<int16_t>(std::clamp<int32_t>(it->second.value, std::numeric_limits<int16_t>::min(),
                                                              std::numeric_limits<int16_t>::max())));
  }
  return {flags(states), values};
}

void clear(Component::States& states, uint16_t clearing, const std::function<int32_t(uint16_t)>& profit,
           Clock::time_point now) {
  for (auto& [kind, state] : states.by_kind) {
    const bool checked = kind >= Kind::POISONED && kind <= Kind::DUMMY_DAMAGE;
    const auto sort = profit(state.status);
    bool ends = false;
    switch (clearing) {
      case Kind::CLEAR_GOOD: ends = checked && sort == 0; break;
      case Kind::CLEAR_BAD: ends = (checked && sort == 1) || kind == Kind::TAUNT; break;
      case Kind::CLEAR_ALL: ends = checked && sort < 2; break;
      case Kind::CLEAR_INVISIBLE: ends = kind == Kind::DISGUISE || kind == Kind::TRANSPARENT; break;
      default: break;
    }
    if (ends) state.ends_at = std::min(state.ends_at, now);
  }
}

void clear_all_good(Component::States& states) {
  for (const auto kind : good_kinds) states.by_kind.erase(kind);
}

int32_t adjust(const Component::States& states, int32_t x, uint16_t inc, uint16_t dec, int32_t floor) {
  if (states.by_kind.empty()) return x;
  return std::max(x + value(states, inc) - value(states, dec), floor);
}

bool bad_lands(int32_t ratio, int32_t caster_level, int32_t caster_int, int32_t res, int32_t avoid, int32_t roll) {
  const auto chance = static_cast<float>(ratio * (caster_level * 2 + caster_int + 20)) /
                      (static_cast<float>(res) * 0.6f + 5.f + static_cast<float>(avoid));
  return chance > static_cast<float>(roll);
}

bool good_lands(int32_t ratio, int32_t level_gap, int32_t roll) { return ratio >= level_gap + roll; }
}  // namespace Effects
