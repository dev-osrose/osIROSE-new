#include "items/repair.h"

#include "combat/battle_stats.h"
#include "components/basic_info.h"
#include "components/computed_values.h"
#include "components/inventory.h"
#include "components/item.h"
#include "components/npc.h"
#include "components/position.h"
#include "entity_system.h"
#include "outbox.h"

#include "srv_appraisal_reply.h"
#include "srv_repaired_from_npc.h"
#include "srv_set_item_life.h"
#include "srv_used_item_to_repair.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

using namespace RoseCommon;
using namespace RoseCommon::Packet;

namespace Items {
namespace {
constexpr uint16_t repair_tool = 315;  // USE_ITEM_REPAIR_ITEM
constexpr uint16_t shield = 261;       // WEAPON_ITEM_SHIELD
constexpr uint16_t told_every = 10;    // the client hears of every tenth life lost

// The item in `slot` with its data, if there is one.
Entity held(const Registry& registry, Entity entity, size_t slot) {
  const auto* inventory = registry.try_get<Component::Inventory>(entity);
  if (!inventory || slot >= inventory->items.size()) return entt::null;
  return inventory->items[slot];
}

// Equipment that can be mended or appraised (IsEquipITEM).
bool equipment(const Registry& registry, Entity item) {
  if (item == entt::null) return false;
  const auto type = registry.get<ItemDef>(item).type;
  return type >= ItemType::ITEM_GOGGLES && type <= ItemType::ITEM_WEAPON_L;
}

bool riding(const Registry& registry, Entity entity) {
  return registry.get<Component::ComputedValues>(entity).moveMode == MoveMode::DRIVE;
}

template <typename Packet>
typename Packet::IndexAndItem shown(EntitySystem& es, Entity entity, size_t slot) {
  typename Packet::IndexAndItem item;
  item.set_index(static_cast<uint8_t>(slot));
  item.set_item(es.item_to_item<Packet>(held(es.registry(), entity, slot)));
  return item;
}
}  // namespace

int64_t npc_repair_fee(uint32_t base_price, uint8_t durability, uint16_t life) {
  return static_cast<int64_t>((static_cast<float>(base_price) + 1000.f) / 400'000.f *
                              (static_cast<float>(durability) + 10.f) *
                              (1100.f - static_cast<float>(std::min<uint16_t>(life, 1100))));
}

int64_t appraisal_fee(uint32_t base_price, uint8_t durability) {
  return static_cast<int64_t>((static_cast<float>(base_price) + 10'000.f) * (static_cast<float>(durability) + 50.f) /
                              10'000.f);
}

uint8_t tool_durability_cost(uint16_t life, uint8_t durability, uint32_t roll) {
  const auto worn = static_cast<float>(1400 - std::min<uint16_t>(life, 1400));
  const auto cost = worn * (static_cast<float>(roll) + 11.f) / (static_cast<float>(durability) + 40.f) / 400.f;
  return static_cast<uint8_t>(std::clamp<int64_t>(static_cast<int64_t>(cost), 0, UINT8_MAX));
}

size_t hit_slot(uint32_t roll, bool with_shield) {
  using P = EquippedPosition;
  constexpr std::array<std::pair<uint32_t, size_t>, 6> shielded{
      {{61, P::WEAPON_L}, {31, P::ARMOR}, {23, P::BOOTS}, {17, P::HELMET}, {10, P::BACKPACK}, {6, P::GAUNTLET}}};
  constexpr std::array<std::pair<uint32_t, size_t>, 5> plain{
      {{65, P::ARMOR}, {47, P::BOOTS}, {32, P::GAUNTLET}, {16, P::BACKPACK}, {8, P::HELMET}}};
  const auto pick = [roll](const auto& table) {
    const auto found = std::find_if(table.begin(), table.end(), [roll](const auto& row) { return roll >= row.first; });
    return found == table.end() ? size_t{P::GOGGLES} : found->second;
  };
  return with_shield ? pick(shielded) : pick(plain);
}

void wear(Registry& registry, Entity entity, size_t slot) {
  const auto item = held(registry, entity, slot);
  if (item == entt::null) return;
  auto& state = registry.get<Component::Item>(item);
  if (state.life == 0) return;
  if (--state.life % told_every == 0) {
    registry.ctx<Outbox>().send(Outbox::To::Entity, entity,
                                SrvSetItemLife::create(static_cast<uint16_t>(slot), state.life));
  }
  if (state.life == 0) Battle::refresh(registry, entity);
}

void wear_weapon(Registry& registry, Entity entity, const Battle::Roll& roll) {
  const auto weapon = held(registry, entity, EquippedPosition::WEAPON_R);
  if (weapon == entt::null || riding(registry, entity)) return;
  if (roll(710) >= registry.get<Component::Item>(weapon).durability + 600) {
    wear(registry, entity, EquippedPosition::WEAPON_R);
  }
}

void wear_armour(Registry& registry, Entity entity, int32_t damage, const Battle::Roll& roll) {
  if (!registry.all_of<Component::Inventory>(entity) || riding(registry, entity)) return;
  // One time in four; the same roll picks the piece.
  const auto pick = static_cast<uint32_t>(roll(400));
  if (pick > 100) return;
  const auto left = held(registry, entity, EquippedPosition::WEAPON_L);
  const bool with_shield = left != entt::null && registry.get<Component::Item>(left).life > 0 &&
                           registry.get<ItemDef>(left).subtype == shield;
  const auto slot = hit_slot(pick, with_shield);
  const auto piece = held(registry, entity, slot);
  if (piece == entt::null || registry.get<Component::Item>(piece).life == 0) return;
  const int32_t against = registry.get<Component::Item>(piece).durability + 10 - static_cast<int32_t>(damage * 0.1);
  if (roll(120) - against >= 0) wear(registry, entity, slot);
}

void repair_at_npc(EntitySystem& es, Entity entity, const CliRepairNpc& packet) {
  auto& registry = es.registry();
  const auto npc = es.get_entity_in_view(entity, packet.get_npc_id());
  if (npc == entt::null || !registry.all_of<Component::Npc>(npc)) return;
  const auto& at = registry.get<Component::Position>(npc);
  const auto& me = registry.get<Component::Position>(entity);
  if (!(std::hypot(at.x - me.x, at.y - me.y) <= repair_reach)) return;
  const size_t slot = packet.get_target_index();
  const auto item = held(registry, entity, slot);
  if (!equipment(registry, item) || registry.get<Component::Item>(item).durability == 0) return;
  auto& state = registry.get<Component::Item>(item);
  const auto fee = npc_repair_fee(registry.get<ItemDef>(item).buy_price, state.durability, state.life);
  auto& zuly = registry.get<Component::Inventory>(entity).zuly;
  if (zuly < fee) return;
  zuly -= fee;
  state.life = full_life;
  Battle::refresh(registry, entity);
  auto told = SrvRepairedFromNpc::create(zuly);
  told.add_items(shown<SrvRepairedFromNpc>(es, entity, slot));
  registry.ctx<Outbox>().send(Outbox::To::Entity, entity, std::move(told));
}

void repair_with_tool(EntitySystem& es, Entity entity, const CliRepairUseItem& packet, const Battle::Roll& roll) {
  auto& registry = es.registry();
  const size_t tool_slot = packet.get_index(), slot = packet.get_target_index();
  const auto tool = held(registry, entity, tool_slot);
  if (tool == entt::null) return;
  const auto& tool_def = registry.get<ItemDef>(tool);
  if (tool_def.type != ItemType::ITEM_CONSUMABLE || tool_def.subtype != repair_tool) return;
  const auto item = held(registry, entity, slot);
  if (!equipment(registry, item) || registry.get<Component::Item>(item).durability == 0) return;
  auto& state = registry.get<Component::Item>(item);
  if (tool_def.add_stat_value == 0) {
    const auto cost = tool_durability_cost(state.life, state.durability, static_cast<uint32_t>(roll(100) - 1));
    state.durability = static_cast<uint8_t>(state.durability - std::min(cost, state.durability));
  }
  state.life = full_life;
  if (--registry.get<Component::Item>(tool).count == 0) {
    registry.get<Component::Inventory>(entity).items[tool_slot] = entt::null;
    registry.destroy(tool);
  }
  Battle::refresh(registry, entity);
  auto told = SrvUsedItemToRepair::create();
  told.add_items(shown<SrvUsedItemToRepair>(es, entity, tool_slot));
  told.add_items(shown<SrvUsedItemToRepair>(es, entity, slot));
  registry.ctx<Outbox>().send(Outbox::To::Entity, entity, std::move(told));
}

void repair_with_tool_packet(EntitySystem& es, Entity entity, const CliRepairUseItem& packet) {
  repair_with_tool(es, entity, packet, Battle::dice());
}

void appraise(EntitySystem& es, Entity entity, const CliAppraisalReq& packet) {
  auto& registry = es.registry();
  const size_t slot = packet.get_index();
  const auto item = held(registry, entity, slot);
  if (!equipment(registry, item) || registry.get<Component::Item>(item).isAppraised) return;
  auto& state = registry.get<Component::Item>(item);
  const auto fee = appraisal_fee(registry.get<ItemDef>(item).buy_price, state.durability);
  auto& zuly = registry.get<Component::Inventory>(entity).zuly;
  const bool done = zuly >= fee;
  if (done) {
    zuly -= fee;
    state.isAppraised = true;
    Battle::refresh(registry, entity);
  }
  SrvAppraisalReply::AppraisalReply result;
  result.set_index(static_cast<uint16_t>(slot));
  result.set_result(done ? 0 : 1);  // 1: not enough money
  registry.ctx<Outbox>().send(Outbox::To::Entity, entity, SrvAppraisalReply::create(result));
}
}  // namespace Items
