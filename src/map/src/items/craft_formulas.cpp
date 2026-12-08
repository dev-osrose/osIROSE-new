#include "items/craft_formulas.h"

#include <algorithm>

namespace Items {
namespace refining {
namespace {
constexpr int32_t max_durability = 120;
constexpr uint16_t weapon = 8;
}  // namespace

uint16_t product_row(uint16_t type, uint8_t grade) { return static_cast<uint16_t>(grade + (type == weapon ? 1 : 11)); }

int64_t cost(uint8_t grade, uint16_t quality, bool by_skill) {
  // Integer products, then a float factor, as in both copies of CCal.
  const int64_t g = grade, q = quality;
  const float value = by_skill ? static_cast<float>((g + 4) * (q + 20)) * 0.9f
                               : static_cast<float>(g * (g + 1) * q * (q + 20)) * 0.2f;
  return static_cast<int64_t>(value);
}

int64_t chance(const Refined& item, uint32_t roll) {
  const int64_t g = item.grade;
  const int64_t top = (g + 2) * (g + 3) * (g * 5 + int64_t{item.quality} * 3 + 250) * (61 + int64_t{roll}) * 320;
  const int64_t bottom =
      int64_t{item.material_quality} * (int64_t{item.durability} + 180) * (int64_t{item.world_product} + 10);
  return top / std::max<int64_t>(bottom, 1) + 200;
}

Outcome outcome(const Refined& item, std::array<uint32_t, 3> rolls) {
  const bool success = chance(item, rolls[0]) < 1000;
  const int32_t g = item.grade;
  const int32_t change =
      (200 + (item.material_quality + 5) * 10 + (1 + static_cast<int32_t>(rolls[1])) * 3 - (g + 6) * 80) / 40;
  const int32_t durability = item.durability;
  if (success) {
    const auto raised = change > 0 ? std::min(durability + change, max_durability) : durability;
    return {true, static_cast<uint8_t>(item.grade + 1), static_cast<uint8_t>(raised), change};
  }
  const auto left = std::clamp(durability + change, 0, max_durability);
  const int32_t lost = (g + 1) * (g + 10) / (41 + static_cast<int32_t>(rolls[2]));
  return {false, static_cast<uint8_t>(std::max(g - lost, 0)), static_cast<uint8_t>(left), left};
}
}  // namespace refining

namespace disassembly {
int64_t gem_cost(uint16_t piece_quality, uint16_t gem_quality, bool by_skill) {
  return by_skill ? piece_quality / 2 + gem_quality : int64_t{piece_quality} * 5 + 50;
}

int64_t cost(uint16_t quality, bool by_skill) { return by_skill ? quality + 30 : int64_t{quality} * 10 + 20; }

GemOut gem_out(uint16_t gem, uint16_t quality, uint32_t roll) {
  if (roll + 1 + quality / 6u > 30) return {Gem::Back, gem};
  if (quality <= 35) return {Gem::Lost, 0};
  return {Gem::Degraded, static_cast<uint16_t>(gem - 1)};
}

uint16_t raw_material(uint16_t raw, uint16_t quality) {
  // Signed, as in C: below quality 20 it rounds toward zero.
  const int32_t grade = std::clamp((static_cast<int32_t>(quality) - 20) / 12, 1, 10);
  return static_cast<uint16_t>(std::max((static_cast<int32_t>(raw) - 421) * 10 + grade, 0));
}

uint32_t material_count(uint16_t count, uint32_t roll, uint8_t durability, uint16_t life) {
  const uint32_t wear = durability / 2u + life / 10u + 100;
  return count * (111 + roll) * wear / 60'000;
}
}  // namespace disassembly
}  // namespace Items
