#pragma once

#include "combat/battle_stats.h"
#include "components/item.h"
#include "game_data.h"
#include "itemdb.h"

#include <array>

// What a player wears, looked up for the stat formulas. Internal to the
// battle stats.
namespace Battle {

// Weapon families by item subtype (ITEM_TYPE in the client), past the ones
// RoseCommon::ItemSubType names.
namespace Weapon {
constexpr uint16_t bare_hands_last = 9;
constexpr uint16_t cart_melee_first = 210;  // on a cart the melee range starts a row early
constexpr uint16_t melee_last = 229;
constexpr uint16_t magic_first = 240;
constexpr uint16_t magic_last = 249;
constexpr uint16_t katar_first = 250;
constexpr uint16_t katar_last = 259;
constexpr uint16_t dual_guns = 253;

constexpr bool between(uint16_t subtype, uint16_t first, uint16_t last) { return subtype >= first && subtype <= last; }
}  // namespace Weapon

// An item in a slot: both null when the slot is empty.
struct Worn {
  const Component::Item* item = nullptr;
  const RoseCommon::ItemDef* def = nullptr;

  explicit operator bool() const { return def != nullptr; }
  // A worn-out item still shows, but gives nothing.
  bool working() const { return def && item->life > 0; }
};

struct Gear {
  // Bonuses of everything worn, by AT_* number.
  std::array<int32_t, At::COUNT> bonus{};
  Worn weapon;  // the right hand's, worn out or not
  Worn arms;    // the cart's arms part, worn out or not
  int32_t defence = 0;
  int32_t resistance = 0;
  int32_t grades = 0;  // the refine grades of the pieces that defend
  GameData::Grade weapon_grade;
  int32_t grade_defence = 0;
  int32_t grade_resistance = 0;
  int32_t durability = 0;  // the armour pieces' and the left hand's
  float ammo_quality = 0;  // of what the weapon shoots
  bool riding = false;     // on a cart only the parts' bonuses count

  int32_t add(uint16_t at) const { return at < bonus.size() ? bonus[at] : 0; }
};

Gear gear_of(const Registry& registry, Entity entity);

// The base stats with what the gear adds (GetCur_STR and so on).
struct Base {
  float level;
  float str;
  float dex;
  float int_;
  float con;
  float sense;
};

Base base_of(const Registry& registry, Entity entity, const Gear& gear);

// Cal_ATTACK and Cal_HIT on a cart.
int32_t cart_attack(const Base& b, const Gear& gear);
int32_t cart_hit(const Base& b, const Gear& gear);

}  // namespace Battle
