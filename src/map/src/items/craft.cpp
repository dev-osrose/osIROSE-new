#include "items/craft.h"

#include "combat/battle_stats.h"
#include "combat/speed.h"
#include "components/basic_info.h"
#include "components/inventory.h"
#include "components/item.h"
#include "components/magic.h"
#include "components/npc.h"
#include "components/position.h"
#include "components/skills.h"
#include "craft_common.h"
#include "entity_system.h"
#include "items/repair.h"
#include "outbox.h"

#include "srv_equip_item.h"

#include <cmath>

using namespace RoseCommon;
using namespace RoseCommon::Packet;
using Result = SrvCraftEnhanceReply::CraftEnhancementResult;

namespace Items {
namespace craft {
namespace {
constexpr uint16_t craft_skill = 2;           // crafting skills' type
constexpr size_t gem_first = 72, gem_end = 132;  // the etc. and riding pages
constexpr uint16_t gem_subtype = 411;
constexpr uint16_t max_option = 300;  // past it, a gem option is a gem's own id

// The worn piece in `slot` takes the gem in `gem_slot`.
void socket_gem(EntitySystem& es, Entity entity, size_t slot, size_t gem_slot) {
  auto& registry = es.registry();
  if (slot >= EquippedPosition::MAX_EQUIP_ITEMS || gem_slot < gem_first || gem_slot >= gem_end) return;
  auto& items = registry.get<Component::Inventory>(entity).items;
  const auto piece = items[slot], gem = items[gem_slot];
  if (piece == entt::null || gem == entt::null) return;
  const auto& piece_def = registry.get<ItemDef>(piece);
  const auto& gem_def = registry.get<ItemDef>(gem);
  if (piece_def.type < ItemType::ITEM_GOGGLES || piece_def.type > ItemType::ITEM_WEAPON_L ||
      gem_def.type != ItemType::ITEM_ETC_GEM || gem_def.subtype != gem_subtype) {
    return;
  }
  auto& held = registry.get<Component::Item>(piece);
  if (!held.hasSocket) return reply(es, entity, Result::GEM_NO_SOCKET, {});
  if (held.gemOpt > max_option) return reply(es, entity, Result::GEM_SOCKET_FULL, {});
  held.gemOpt = gem_def.id;
  if (--registry.get<Component::Item>(gem).count == 0) {
    items[gem_slot] = entt::null;
    registry.destroy(gem);
  }
  Battle::refresh(registry, entity);
  reply(es, entity, Result::GEM_SUCCESS, {slot, gem_slot});
  // Others see the piece with its gem.
  auto shown = SrvEquipItem::create(registry.get<Component::BasicInfo>(entity).id, static_cast<int16_t>(slot),
                                    es.item_to_equipped<SrvEquipItem>(piece));
  shown.set_move_speed(static_cast<int16_t>(Battle::base_run_speed(registry, entity)));
  registry.ctx<Outbox>().send(Outbox::To::Nearby, entity, std::move(shown));
}
}  // namespace

bool may_craft(EntitySystem& es, Entity entity, By by, int32_t making) {
  auto& registry = es.registry();
  if (by.skill) {
    const auto& skills = registry.get<Component::Skills>(entity).skills;
    if (by.who >= skills.size()) return false;
    const auto& rows = es.game_data().skills;
    const auto row = rows.find(skills[by.who].get_id());
    return row != rows.end() && row->second.kind == craft_skill && row->second.power == making;
  }
  const auto npc = es.get_entity_in_view(entity, by.who);
  if (npc == entt::null || !registry.all_of<Component::Npc>(npc)) return false;
  const auto& at = registry.get<Component::Position>(npc);
  const auto& me = registry.get<Component::Position>(entity);
  return std::hypot(at.x - me.x, at.y - me.y) <= repair_reach;
}

bool pay(Registry& registry, Entity entity, By by, int64_t cost) {
  if (by.skill) {
    auto& mp = registry.get<Component::Magic>(entity).mp;
    if (mp < cost) return false;
    mp -= static_cast<int32_t>(cost);
    return true;
  }
  auto& zuly = registry.get<Component::Inventory>(entity).zuly;
  if (zuly < cost) return false;
  zuly -= cost;
  return true;
}

Taken materials_for(const Registry& registry, Entity entity, const GameData::Product& product,
                    std::span<const size_t> slots, size_t steps, size_t first, size_t end) {
  const auto& items = registry.get<Component::Inventory>(entity).items;
  Taken taken;
  for (size_t n = 0; n < steps && n < product.materials.size(); ++n) {
    const auto [number, count] = product.materials[n];
    const size_t slot = n < slots.size() ? slots[n] : 0;
    if (slot < first || slot >= end || items[slot] == entt::null) return {Materials::Wrong, {}, 0};
    const auto& def = registry.get<ItemDef>(items[slot]);
    const bool fits = n == 0 && product.raw_material != 0 ? def.subtype == product.raw_material
                                                          : def.type == number / 1000 && def.id == number % 1000;
    if (!fits || (!def.is_stackable && taken.counts.contains(slot))) return {Materials::Wrong, {}, 0};
    if (n == 0) taken.quality = def.quality;
    const auto held = registry.get<Component::Item>(items[slot]).count;
    auto& used = taken.counts[slot];
    used = def.is_stackable ? used + count : held;
    if (held < used) return {Materials::Short, {}, 0};
  }
  return taken;
}

void use_materials(Registry& registry, Entity entity, const std::map<size_t, uint32_t>& counts) {
  auto& items = registry.get<Component::Inventory>(entity).items;
  for (const auto& [slot, count] : counts) {
    if ((registry.get<Component::Item>(items[slot]).count -= count) == 0) {
      registry.destroy(items[slot]);
      items[slot] = entt::null;
    }
  }
}

uint32_t below(const Battle::Roll& roll, int32_t n) { return static_cast<uint32_t>(roll(n) - 1); }

SrvCraftEnhanceReply reply_packet(EntitySystem& es, Entity entity, Result result, const std::vector<size_t>& slots) {
  auto packet = SrvCraftEnhanceReply::create(result);
  const auto& items = es.registry().get<Component::Inventory>(entity).items;
  for (const auto slot : slots) {
    SrvCraftEnhanceReply::IndexAndItem shown;
    shown.set_index(static_cast<uint8_t>(slot));
    shown.set_item(es.item_to_item<SrvCraftEnhanceReply>(items[slot]));
    packet.add_items(shown);
  }
  return packet;
}

void reply(EntitySystem& es, Entity entity, Result result, const std::vector<size_t>& slots) {
  es.registry().ctx<Outbox>().send(Outbox::To::Entity, entity, reply_packet(es, entity, result, slots));
}
}  // namespace craft

void craft_enhance(EntitySystem& es, Entity entity, const RoseCommon::Packet::CliCraftEnhanceReq& packet,
                   const Battle::Roll& roll) {
  using Request = CliCraftEnhanceReq;
  const auto type = packet.get_enhancement();
  if (type == Request::GEM) return craft::socket_gem(es, entity, packet.get_gem_target(), packet.get_gem_source());
  // A skill slot or an NPC is never negative.
  if (packet.get_by() < 0) return;
  const craft::By by{type == Request::DISASSEMBLE_SKILL || type == Request::UPGRADE_SKILL,
                     static_cast<uint16_t>(packet.get_by())};
  switch (type) {
    case Request::DISASSEMBLE_SKILL:
    case Request::DISASSEMBLE_NPC:
      return craft::disassemble(es, entity, by, packet.get_target(), roll);
    case Request::UPGRADE_SKILL:
    case Request::UPGRADE_NPC:
      return craft::refine(es, entity, by, packet.get_target(), packet.get_materials(), roll);
    default:
      return;
  }
}

void craft_enhance_packet(EntitySystem& es, Entity entity, const RoseCommon::Packet::CliCraftEnhanceReq& packet) {
  craft_enhance(es, entity, packet, Battle::dice());
}
}  // namespace Items
