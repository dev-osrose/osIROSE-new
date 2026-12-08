#include "beginner_spots.h"

#include <array>

namespace CharacterDb {
namespace {
// s_BeginnerPOS (SHO_WS WS_ThreadSQL.cpp).
constexpr std::array<Spot, 5> spots{{
    {530500, 539500}, {568700, 520222}, {568000, 473400}, {512100, 469900}, {499900, 515600}}};
}  // namespace

Spot beginner_spot(uint16_t choice, const std::function<uint32_t(uint32_t)>& random) {
  return spots[choice < spots.size() ? choice : random(spots.size()) % spots.size()];
}

}  // namespace CharacterDb
