#pragma once

#include <array>
#include <cstdint>

// The original's crafting numbers, as both its server and client reckon
// them (CCal): refining (Get*_WhenUpgradeEQUIP) and taking apart
// (Get*_WhenBreakup*). Floats are float, and whole-number divisions kept.
namespace Items {
namespace refining {
constexpr uint8_t max_grade = 9;  // items at this grade refine no further

// The product row listing what refining an item of `type` from `grade` takes.
uint16_t product_row(uint16_t type, uint8_t grade);
// What refining from `grade` an item of `quality` costs: MP by skill, zuly
// at an NPC.
int64_t cost(uint8_t grade, uint16_t quality, bool by_skill);

struct Refined {
  uint8_t grade;
  uint8_t durability;
  uint16_t quality;
  uint16_t material_quality;
  int32_t world_product;
};
struct Outcome {
  bool success;
  uint8_t grade;
  uint8_t durability;
  int32_t shown;  // the reply's count: the durability change on success, the new durability on failure
};
// The roll's SUC (below 1000 succeeds); `roll` is a RANDOM(100), 0 to 99.
int64_t chance(const Refined&, uint32_t roll);
// With the three RANDOM(100) rolls in order: the chance, the durability, the
// grades lost on failure.
Outcome outcome(const Refined&, std::array<uint32_t, 3> rolls);
}  // namespace refining

namespace disassembly {
// What taking a socketed gem out costs: MP by skill, zuly at an NPC.
int64_t gem_cost(uint16_t piece_quality, uint16_t gem_quality, bool by_skill);
// What taking an item apart costs.
int64_t cost(uint16_t quality, bool by_skill);

enum class Gem { Back, Degraded, Lost };
struct GemOut {
  Gem what;
  uint16_t id;  // the gem that comes out, 0 when lost
};
// Gem `gem` of `quality`, with `roll` a RANDOM(100), 0 to 99.
GemOut gem_out(uint16_t gem, uint16_t quality, uint32_t roll);
// The natural item (type 12) a raw material kind gives from an item of `quality`.
uint16_t raw_material(uint16_t raw, uint16_t quality);
// How many of a material listed `count` times an item gives; `roll` a
// RANDOM(40); durability 0 and life 100 for what is not equipment.
uint32_t material_count(uint16_t count, uint32_t roll, uint8_t durability, uint16_t life);
}  // namespace disassembly
}  // namespace Items
