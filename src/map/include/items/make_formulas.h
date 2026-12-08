#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>

// Making's numbers, as both the original server and client reckon them
// (CCal::Get*_WhenCreateITEM). Floats are float, whole-number divisions kept.
namespace Items::making {
constexpr size_t max_steps = 4;

// The maker's side.
struct Maker {
  int32_t con;
  int32_t sense;
  int32_t level;
  int32_t skill_level;
  int32_t world_product;
};
// The item's side.
struct Recipe {
  int32_t difficulty;
  int32_t quality;
  int32_t materials;         // how many the product row lists
  int32_t material_quality;  // the step 0 material's
};
// How the steps went.
struct Steps {
  std::array<int16_t, max_steps> reached{};  // each step's points, as the reply has them (0: not reached)
  std::optional<size_t> failed_at;           // the step that fell short
  int32_t plus = 0;                          // what the steps went over by: a better item
};
// One RANDOM(100) a step, as many as the row has materials.
Steps steps(Maker, Recipe, std::span<const uint32_t> rolls);

// What an equipment item made is like.
struct Made {
  uint8_t durability;
  bool has_socket;
  bool is_appraised;
  uint16_t option;  // m_nGEM_OP, 0 for none
};
// Equipment of table `durability` and `rarity` type, made with `plus`; the
// rolls are the durability's, the socket's and the option's RANDOM(100).
Made made(Maker, Recipe, uint16_t durability, uint16_t rarity, int32_t plus, std::array<uint32_t, 3> rolls);
}  // namespace Items::making
