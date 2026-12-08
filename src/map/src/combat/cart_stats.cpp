#include "gear.h"

#include "dataconsts.h"

// A player on its cart (Cal_BattleAbility's riding branch): attack from the
// weapon and the arms part, hit from the arms part.
using namespace RoseCommon;

namespace Battle {
namespace {
// As the client works it out: the multiplier on the whole cut sum.
int32_t cut(float sum, float times) { return static_cast<int32_t>(static_cast<float>(static_cast<int32_t>(sum)) * times); }
}  // namespace

int32_t cart_attack(const Base& b, const Gear& gear) {
  using namespace Weapon;
  // A worn-out weapon or arms part adds no power.
  const float weapon = gear.weapon.working() ? gear.weapon.def->atk : 0.f;
  const int32_t arms = gear.arms.working() ? gear.arms.def->atk : 0;
  const uint16_t kind = gear.weapon ? gear.weapon.def->subtype : 0;
  const float term = weapon + static_cast<float>(gear.weapon_grade.attack) + static_cast<float>(arms);
  int32_t value = 0;
  if (kind == ItemSubType::BOW || kind == ItemSubType::XBOW) {
    value = cut((b.dex * 0.52f + b.str * 0.1f + b.level * 0.1f + 3.f) +
                    term * (b.dex * 0.04f + b.sense * 0.03f + 29.f) / 60.f,
                1.03f);
  } else if (kind == ItemSubType::GUN || kind == dual_guns) {
    value = cut((b.dex * 0.3f + b.con * 0.47f + b.level * 0.1f + 6.4f) +
                    term * (b.con * 0.04f + b.sense * 0.05f + 29.f) / 60.f,
                1.032f);
  } else if (kind == ItemSubType::LAUNCHER) {
    value = cut((b.str * 0.32f + b.con * 0.45f + b.level * 0.1f + 8.f) +
                    term * (b.con * 0.04f + b.sense * 0.05f + 29.f) / 60.f,
                1.033f);
  } else if (kind == ItemSubType::STAFF) {
    value = static_cast<int32_t>((b.str * 0.4f + b.int_ * 0.4f + b.level * 0.2f) +
                                 term * (b.int_ * 0.05f + 29.f) / 60.f * 1.03f);
  } else if (between(kind, magic_first, magic_last)) {
    value = cut((b.int_ * 0.6f + b.level * 0.2f) + term * (b.sense * 0.1f + 26.f) / 54.f, 1.025f);
  } else if (kind == ItemSubType::DUAL_WIELD) {
    value = cut((b.str * 0.63f + b.dex * 0.45f + b.level * 0.2f) + term * (b.dex * 0.05f + 25.f) / 52.f, 1.032f);
  } else if (between(kind, katar_first, katar_last)) {
    value = cut((b.str * 0.42f + b.dex * 0.55f + b.level * 0.2f) + term * (b.dex * 0.05f + 20.f) / 42.f, 1.032f);
  } else if (between(kind, cart_melee_first, melee_last)) {
    // One- and two-handed: the client works these in doubles.
    const double str = b.str, level = b.level;
    const double sum = (str * 0.75 + level * 0.2) + static_cast<double>(term) * (str * 0.05 + 29.0) / 60.0;
    value = static_cast<int32_t>(static_cast<double>(static_cast<int32_t>(sum)) * static_cast<double>(1.033f));
  } else {
    value = static_cast<int32_t>(b.str * 0.5f + b.dex * 0.3f + b.level * 0.2f + static_cast<float>(arms / 2));
  }
  return value + gear.add(At::ATTACK);
}

int32_t cart_hit(const Base& b, const Gear& gear) {
  if (!gear.arms.working()) return gear.add(At::HIT);
  const float con_part = static_cast<float>(static_cast<int32_t>((b.con + 10.f) * 0.8f));
  const float quality_part = static_cast<float>(static_cast<int32_t>(gear.arms.def->quality * 1.2f));
  return static_cast<int32_t>(con_part + b.level * 0.5f + quality_part) + gear.add(At::HIT);
}

}  // namespace Battle
