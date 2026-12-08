#include "gear.h"
#include "skills/passives.h"

#include "components/computed_values.h"
#include "components/inventory.h"
#include "components/level.h"
#include "components/stats.h"
#include "dataconsts.h"

#include <memory>

using namespace RoseCommon;

namespace Battle {
namespace {
// Item options run to 300; a gem option is the gem's own item id, past them.
constexpr uint16_t max_option = 300;

Worn worn(const Registry& registry, Entity item) {
  if (item == entt::null || !registry.valid(item)) return {};
  const auto* def = registry.try_get<ItemDef>(item);
  const auto* state = registry.try_get<Component::Item>(item);
  if (!def || !state) return {};
  return {state, def};
}

bool counts_for_durability(size_t slot) {
  switch (slot) {
    case EquippedPosition::HELMET:
    case EquippedPosition::ARMOR:
    case EquippedPosition::BACKPACK:
    case EquippedPosition::GAUNTLET:
    case EquippedPosition::BOOTS:
    case EquippedPosition::WEAPON_L:
      return true;
    default:
      return false;
  }
}

void add_bonuses(Gear& gear, const std::vector<ItemBonus>& bonuses) {
  for (const auto& bonus : bonuses) {
    // On a cart only what the gear adds to the weight counts.
    if (gear.riding && bonus.type != At::WEIGHT) continue;
    if (bonus.type < gear.bonus.size()) gear.bonus[bonus.type] += bonus.value;
  }
}

void add_equipment(Gear& gear, const GameData& data, size_t slot, const Worn& piece) {
  if (slot == EquippedPosition::WEAPON_R) gear.weapon = piece;
  if (!piece.working()) return;
  const auto& item = *piece.item;
  const auto& def = *piece.def;
  add_bonuses(gear, def.bonuses);
  // A socketed gem (Cal_AddAbility), counted once the piece is appraised or
  // has a socket.
  if (item.gemOpt > max_option && (item.isAppraised || item.hasSocket)) {
    if (const auto* gem = data.item(ItemType::ITEM_ETC_GEM, item.gemOpt)) add_bonuses(gear, gem->gem_bonuses);
  }
  gear.defence += def.def;
  gear.resistance += def.resistance;
  const auto grade = data.grade(item.refine);
  if (slot == EquippedPosition::WEAPON_R) gear.weapon_grade = grade;
  if (def.def > 0) {
    gear.grades += item.refine;
    gear.grade_defence += grade.defence;
  }
  if (def.resistance > 0) gear.grade_resistance += grade.resistance;
  if (counts_for_durability(slot)) gear.durability += item.durability;
}

// On a cart (Cal_AddAbility): the mounted parts that still work add their
// bonuses, and their refine grades the defence.
void add_ride_part(Gear& gear, const GameData& data, size_t slot, const Worn& part) {
  if (slot == RidingItem::ARMS) gear.arms = part;
  if (!part.working()) return;
  for (const auto& bonus : part.def->bonuses) {
    if (bonus.type < gear.bonus.size()) gear.bonus[bonus.type] += bonus.value;
  }
  gear.grade_defence += data.grade(part.item->refine).defence;
}
}  // namespace

int shot_slot(uint16_t subtype) {
  switch (subtype) {
    case ItemSubType::BOW:
    case ItemSubType::XBOW:
      return FIRST_BULLET_SLOT + BulletType::ARROW;
    case ItemSubType::GUN:
    case Weapon::dual_guns:
      return FIRST_BULLET_SLOT + BulletType::BULLET;
    case ItemSubType::LAUNCHER:
      return FIRST_BULLET_SLOT + BulletType::THROW;
    default:
      return 0;
  }
}

Gear gear_of(const Registry& registry, Entity entity) {
  const auto& data = *registry.ctx<std::shared_ptr<const GameData>>();
  const auto& inventory = registry.get<Component::Inventory>(entity);
  Gear gear;
  gear.riding = registry.get<Component::ComputedValues>(entity).moveMode == MoveMode::DRIVE;
  for (size_t slot = EquippedPosition::GOGGLES; slot < EquippedPosition::MAX_EQUIP_ITEMS; ++slot) {
    if (const auto piece = worn(registry, inventory.items[slot])) add_equipment(gear, data, slot, piece);
  }
  if (gear.riding) {
    for (size_t slot = RidingItem::BODY; slot <= RidingItem::ARMS; ++slot) {
      if (const auto part = worn(registry, inventory.items[slot])) add_ride_part(gear, data, slot, part);
    }
  }
  // Cal_ATTACK: the quality of what the weapon shoots.
  if (const int slot = gear.weapon ? shot_slot(gear.weapon.def->subtype) : 0) {
    const auto ammo = worn(registry, inventory.items[slot]);
    if (ammo && ammo.item->count > 0) gear.ammo_quality = ammo.def->quality;
  }
  return gear;
}

Base base_of(const Registry& registry, Entity entity, const Gear& gear) {
  const auto& stats = registry.get<Component::Stats>(entity);
  // Gear, then passives on what the gear gives (Cal_BattleAbility); on a
  // cart passives raise no stats.
  const auto stat = [&](uint16_t base, uint16_t at) {
    const int32_t with_gear = base + gear.add(at);
    return static_cast<float>(gear.riding ? with_gear : Passive::raise(registry, entity, at, with_gear));
  };
  return {static_cast<float>(registry.get<Component::Level>(entity).level),
          stat(stats.str, At::STR),
          stat(stats.dex, At::DEX),
          stat(stats.int_, At::INT),
          stat(stats.con, At::CON),
          stat(stats.sense, At::SENSE)};
}

}  // namespace Battle
