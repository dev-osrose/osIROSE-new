#include "items/ammo.h"

#include "combat/battle_stats.h"
#include "components/basic_info.h"
#include "components/inventory.h"
#include "components/item.h"
#include "entity_system.h"
#include "items/bag.h"
#include "items/slots.h"
#include "outbox.h"

#include "srv_equip_projectile.h"
#include "srv_set_item.h"

#include <algorithm>

using namespace RoseCommon;
using namespace RoseCommon::Packet;

namespace Items {
namespace {
// Those in view see what `entity` shoots from shot slot `shot`
// (Send_gsv_SET_BULLET: 0 for nothing).
void show_shot(Registry& registry, Entity entity, size_t shot) {
  const auto held = registry.get<Component::Inventory>(entity).items[first_shot_slot + shot];
  SrvEquipProjectile::ProjectileData shown;
  shown.set_type(static_cast<uint16_t>(shot));
  shown.set_id(held == entt::null ? 0 : registry.get<ItemDef>(held).id);
  registry.ctx<Outbox>().send(Outbox::To::Nearby, entity,
                              SrvEquipProjectile::create(registry.get<Component::BasicInfo>(entity).id, shown));
}

// The shot slot the right-hand weapon shoots from; 0 if it shoots nothing.
size_t shooting_slot(const Registry& registry, Entity entity) {
  const auto* inventory = registry.try_get<Component::Inventory>(entity);
  if (!inventory) return 0;  // a monster
  const auto weapon = inventory->items[EquippedPosition::WEAPON_R];
  return weapon == entt::null ? 0 : static_cast<size_t>(Battle::shot_slot(registry.get<ItemDef>(weapon).subtype));
}

void destroy_at(Registry& registry, Entity entity, size_t slot) {
  auto& items = registry.get<Component::Inventory>(entity).items;
  registry.destroy(items[slot]);
  items[slot] = entt::null;
}
}  // namespace

bool fits_shot(size_t shot, uint16_t subtype) {
  switch (shot) {
    case BulletType::ARROW:
      return subtype == 431;
    case BulletType::BULLET:
      return subtype == 432;
    case BulletType::THROW:
      return subtype == 421 || subtype == 422 || subtype == 423 || subtype == 433;
    default:
      return false;
  }
}

void equip_projectile(EntitySystem& es, Entity entity, const CliEquipProjectile& packet) {
  auto& registry = es.registry();
  const size_t shot = packet.get_projectile().get_type(), from = packet.get_projectile().get_index();
  if (shot >= shot_kinds) return;
  const size_t slot = first_shot_slot + shot;
  auto& items = registry.get<Component::Inventory>(entity).items;
  size_t other = from;
  if (from == 0) {
    // Back into the bag, onto a stack of the same if one has room.
    if (items[slot] == entt::null) return;
    const auto count = registry.get<Component::Item>(items[slot]).count;
    const auto to = room_for(registry, entity, registry.get<ItemDef>(items[slot]), count);
    if (!to) return;
    other = *to;
    if (items[other] != entt::null) {
      registry.get<Component::Item>(items[other]).count += count;
      destroy_at(registry, entity, slot);
    } else {
      std::swap(items[slot], items[other]);
    }
  } else {
    if (!is_bag_slot(from) || items[from] == entt::null) return;
    const auto& def = registry.get<ItemDef>(items[from]);
    if (def.type != ItemType::ITEM_ETC || !fits_shot(shot, def.subtype)) return;
    const auto held = items[slot];
    if (held != entt::null && registry.get<ItemDef>(held).id == def.id && registry.get<ItemDef>(held).type == def.type) {
      // One stack, up to its most; what is left stays in the bag.
      auto& into = registry.get<Component::Item>(held).count;
      auto& left = registry.get<Component::Item>(items[from]).count;
      const auto moved = std::min<uint32_t>(left, MAX_STACK - std::min<uint32_t>(into, MAX_STACK));
      into += moved;
      if ((left -= moved) == 0) destroy_at(registry, entity, from);
    } else {
      std::swap(items[slot], items[from]);
    }
  }
  Battle::refresh(registry, entity);
  auto set = SrvSetItem::create();
  for (const auto at : {slot, other}) {
    SrvSetItem::IndexAndItem shown;
    shown.set_index(static_cast<uint8_t>(at));
    shown.set_item(es.item_to_item<SrvSetItem>(items[at]));
    set.add_items(shown);
  }
  registry.ctx<Outbox>().send(Outbox::To::Entity, entity, std::move(set));
  show_shot(registry, entity, shot);
}

bool use_shots(Registry& registry, Entity entity, uint32_t shots) {
  const auto slot = shooting_slot(registry, entity);
  if (slot == 0) return true;
  const auto ammo = registry.get<Component::Inventory>(entity).items[slot];
  if (ammo == entt::null) return false;
  auto& count = registry.get<Component::Item>(ammo).count;
  if (count < shots) return false;
  if ((count -= shots) == 0) {
    destroy_at(registry, entity, slot);
    Battle::refresh(registry, entity);
    show_shot(registry, entity, slot - first_shot_slot);
  }
  return true;
}

bool has_shots(const Registry& registry, Entity entity, uint32_t shots) {
  const auto slot = shooting_slot(registry, entity);
  if (slot == 0) return true;
  const auto ammo = registry.get<Component::Inventory>(entity).items[slot];
  return ammo != entt::null && registry.get<Component::Item>(ammo).count >= shots;
}
}  // namespace Items
