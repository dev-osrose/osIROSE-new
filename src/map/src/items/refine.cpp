#include "components/basic_info.h"
#include "components/inventory.h"
#include "components/item.h"
#include "craft_common.h"
#include "entity_system.h"
#include "items/craft.h"
#include "items/craft_formulas.h"
#include "items/economy.h"
#include "outbox.h"

#include "srv_craft_status.h"

// Refining equipment, by skill or at an NPC (Proc_CRAFT_UPGRADE_REQ): the
// materials are all checked before anything is used or charged.

using namespace RoseCommon;
using namespace RoseCommon::Packet;
using Result = SrvCraftEnhanceReply::CraftEnhancementResult;

namespace Items::craft {
namespace {
constexpr size_t material_first = 72, material_end = 102;  // the etc. page
}  // namespace

void refine(EntitySystem& es, Entity entity, By by, size_t slot, std::array<uint8_t, 3> slots,
            const Battle::Roll& roll) {
  auto& registry = es.registry();
  if (slot < bag_first || slot > bag_last || !may_craft(es, entity, by, refining_making)) return;
  auto& items = registry.get<Component::Inventory>(entity).items;
  const auto target = items[slot];
  if (target == entt::null) return;
  const auto& def = registry.get<ItemDef>(target);
  const auto shown_type = static_cast<int8_t>(def.type);
  const auto shown_id = static_cast<int16_t>(def.id);
  auto& item = registry.get<Component::Item>(target);
  if (def.type < ItemType::ITEM_GOGGLES || def.type > ItemType::ITEM_WEAPON_L || item.refine >= refining::max_grade) {
    return;
  }
  const auto* product = es.game_data().product(refining::product_row(def.type, item.refine));
  if (!product) return;
  const std::vector<size_t> named(slots.begin(), slots.end());
  const auto used = materials_for(registry, entity, *product, named, product->materials.size(), material_first,
                                  material_end);
  if (used.why != Materials::Ok || used.quality == 0) {
    return reply(es, entity, Result::UPGRADE_INVALID_MATERIALS, {});
  }
  const std::array rolls{below(roll, 100), below(roll, 100), below(roll, 100)};
  if (!pay(registry, entity, by, refining::cost(item.refine, def.quality, by.skill))) return;

  const auto done = refining::outcome({item.refine, item.durability, def.quality, used.quality, world_product}, rolls);
  // Before any material goes: destroying one moves other items' components
  // (`def` and `item` too).
  item.refine = done.grade;
  item.durability = done.durability;
  std::vector<size_t> changed;
  for (const auto& [material, count] : used.counts) changed.push_back(material);
  use_materials(registry, entity, used.counts);
  changed.push_back(slot);

  // Those in view see it start (REPORT_ITEM_UPGRADE_START).
  auto& outbox = registry.ctx<Outbox>();
  outbox.send(Outbox::To::Nearby, entity,
              SrvCraftStatus::create(registry.get<Component::BasicInfo>(entity).id, SrvCraftStatus::UPGRADE_START,
                                     shown_type, shown_id));
  auto packet = reply_packet(es, entity, done.success ? Result::UPGRADE_SUCCESS : Result::UPGRADE_FAIL, changed);
  // What the client shows: a count on an empty item at slot 0.
  SrvCraftEnhanceReply::Item count{};
  SrvCraftEnhanceReply::Data shown_count{};
  shown_count.set_count(static_cast<uint32_t>(done.shown));
  count.set_data(shown_count);
  SrvCraftEnhanceReply::IndexAndItem last;
  last.set_index(0);
  last.set_item(count);
  packet.add_items(last);
  outbox.send(Outbox::To::Entity, entity, std::move(packet));
}
}  // namespace Items::craft
