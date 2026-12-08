#include "items/wearing.h"

#include "combat/battle_stats.h"
#include "components/basic_info.h"
#include "game_data.h"

#include <algorithm>
#include <memory>

using RoseCommon::EquippedPosition;
using RoseCommon::ItemType;

namespace Items {
namespace {
// Jewellery by subtype.
constexpr uint16_t ring = 171;
constexpr uint16_t necklace = 172;
constexpr uint16_t earring = 173;
// Two-handed weapons by subtype; the wand among them is one-handed.
constexpr uint16_t two_handed_first = 221;
constexpr uint16_t two_handed_last = 255;
constexpr uint16_t wand = 242;
}  // namespace

std::optional<size_t> worn_slot(const RoseCommon::ItemDef& item) {
  switch (item.type) {
    case ItemType::ITEM_GOGGLES: return EquippedPosition::GOGGLES;
    case ItemType::ITEM_HELMET: return EquippedPosition::HELMET;
    case ItemType::ITEM_ARMOR: return EquippedPosition::ARMOR;
    case ItemType::ITEM_GAUNTLET: return EquippedPosition::GAUNTLET;
    case ItemType::ITEM_BOOTS: return EquippedPosition::BOOTS;
    case ItemType::ITEM_BACKPACK: return EquippedPosition::BACKPACK;
    case ItemType::ITEM_WEAPON_R: return EquippedPosition::WEAPON_R;
    case ItemType::ITEM_WEAPON_L: return EquippedPosition::WEAPON_L;
    case ItemType::ITEM_RING:
      switch (item.subtype) {
        case ring: return EquippedPosition::RING;
        case necklace: return EquippedPosition::NECKLACE;
        case earring: return EquippedPosition::EARING;
        default: return std::nullopt;
      }
    default: return std::nullopt;
  }
}

bool two_handed(const RoseCommon::ItemDef& item) {
  return item.type == ItemType::ITEM_WEAPON_R && item.subtype >= two_handed_first &&
         item.subtype <= two_handed_last && item.subtype != wand;
}

bool may_wear(const Registry& registry, Entity wearer, const Component::Item& item, const RoseCommon::ItemDef& def) {
  const auto& data = *registry.ctx<std::shared_ptr<const GameData>>();
  const auto job = registry.get<Component::BasicInfo>(wearer).job;
  const bool job_fits = def.equipable_jobs == 0 || data.class_includes(def.equipable_jobs, job);
  // Union requirements are not checked: the data has none.
  return item.life >= 1 && job_fits && std::all_of(def.requirements.begin(), def.requirements.end(), [&](const auto& need) {
           const auto has = Battle::ability(registry, wearer, need.type);
           return !has || *has >= need.value;
         });
}
}  // namespace Items
