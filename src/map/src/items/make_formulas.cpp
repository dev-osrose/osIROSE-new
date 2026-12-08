#include "items/make_formulas.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace Items::making {
namespace {
// A float to a whole number: towards zero, held to
// the type's range, NaN as 0.
template <typename T>
T whole(float value) {
  if (std::isnan(value)) return 0;
  const auto low = static_cast<float>(std::numeric_limits<T>::min());
  const auto high = static_cast<float>(std::numeric_limits<T>::max());
  if (value <= low) return std::numeric_limits<T>::min();
  if (value >= high) return std::numeric_limits<T>::max();
  return static_cast<T>(value);
}
}  // namespace

Steps steps(Maker maker, Recipe recipe, std::span<const uint32_t> rolls) {
  const int32_t dif = recipe.difficulty, qual = recipe.quality, n = recipe.materials, mat = recipe.material_quality;
  const float cl = static_cast<float>(maker.con / std::max(maker.level, 1)) * 100.0f;
  const float dif_f = static_cast<float>(dif), qual_f = static_cast<float>(qual), mat_f = static_cast<float>(mat);
  std::array<float, max_steps> pro{};
  Steps steps;
  for (size_t i = 0; i < rolls.size() && i < max_steps; ++i) {
    const float r = static_cast<float>(rolls[i]);
    float suc = 0, reached = 0, weight = 0;
    switch (i) {
      case 0:
        suc = static_cast<float>((dif + 35) * (qual + 15)) / 16.0f;
        reached = (mat_f * (r + 71.0f)) * (cl + dif_f / 2.0f + 430.0f) * static_cast<float>(maker.world_product) /
                  800'000.0f;
        break;
      case 1:
        suc = static_cast<float>(((dif + 15) * (qual + 140)) / (n + 3)) / 4.0f;
        reached = (mat_f + dif_f / 2.0f) * (r + 101.0f) * (cl + static_cast<float>(mat * 2 + 600)) /
                  static_cast<float>(n + 7) / 1600.0f;
        weight = 20.0f;
        break;
      case 2:
        suc = static_cast<float>(((dif + 90) * (qual + 30)) / (n + 3)) / 4.0f;
        reached = (pro[0] / 6.0f + qual_f) * (r + 81.0f) * (cl + static_cast<float>(mat * 2 + 500)) /
                  static_cast<float>(n + 7) / 2000.0f;
        weight = 10.0f;
        break;
      default:
        suc = static_cast<float>(((dif + 40) * (qual + 60)) / (n + 2)) / 6.0f;
        reached = (pro[0] + pro[1] + 40.0f) * (r + 51.0f) / 200.0f;
        weight = 10.0f;
        break;
    }
    pro[i] = reached;
    steps.reached[i] = whole<int16_t>(reached);
    steps.plus += i == 0 ? whole<int16_t>((reached - suc) * 30.0f / (reached + qual_f))
                         : whole<int32_t>((reached - suc) * weight / reached);
    if (reached < suc) {
      steps.failed_at = i;
      break;
    }
  }
  return steps;
}

Made made(Maker maker, Recipe recipe, uint16_t durability, uint16_t rarity, int32_t plus,
          std::array<uint32_t, 3> rolls) {
  constexpr uint16_t always_socket = 1, maybe_socket = 2;
  const float plus_f = static_cast<float>(plus);
  const int32_t qual = recipe.quality;
  const float lasting = (static_cast<float>(durability) + 15.0f) *
                        (plus_f * 1.3f + static_cast<float>(maker.skill_level * 2) + 120.0f) /
                        static_cast<float>(rolls[0] + 81) * 0.6f;
  Made made{static_cast<uint8_t>(std::clamp(whole<int32_t>(lasting), 0, 100)), false, false, 0};
  const float sl = static_cast<float>(maker.sense / std::max(maker.level, 1));
  bool socket = rarity == always_socket;
  if (rarity == maybe_socket) {
    const float t = (sl * 40.0f + 400.0f) * (plus_f * 1.8f + static_cast<float>(qual) * 0.4f + 8.0f) * 0.2f /
                        static_cast<float>(rolls[1] + 51) -
                    100.0f;
    socket = whole<int32_t>(t) >= 1;
  }
  if (socket) {
    made.has_socket = made.is_appraised = true;
  } else if (rarity == 0 || rarity == maybe_socket) {
    const int32_t t = 1 + static_cast<int32_t>(rolls[2]);
    const float option = (((sl / 2.0f) * 50.0f + 220.0f) * static_cast<float>(plus + 20) * 0.4f +
                          static_cast<float>(recipe.difficulty * 35) - 1600.0f - static_cast<float>(t)) /
                             static_cast<float>(t + 17) -
                         85.0f;
    if (const auto whole_option = whole<int32_t>(option); whole_option > 0) {
      made.is_appraised = true;
      const int32_t modulo = whole<int32_t>(static_cast<float>(qual + 12) * 3.2f);
      made.option = static_cast<uint16_t>(whole_option % std::clamp(modulo, 1, 300));
    }
  }
  return made;
}
}  // namespace Items::making
