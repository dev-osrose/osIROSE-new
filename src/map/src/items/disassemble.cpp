#include "components/inventory.h"
#include "components/item.h"
#include "craft_common.h"
#include "entity_system.h"
#include "items/bag.h"
#include "items/craft.h"
#include "items/craft_formulas.h"

#include <algorithm>
#include <map>
#include <optional>

// Taking items apart, by skill or at an NPC (Proc_CRAFT_BREAKUP_REQ): a
// socketed gem comes out first; otherwise the item gives the materials of
// its product row. What comes out must all fit in the bag, or nothing
// happens; nothing goes on the ground.

using namespace RoseCommon;
using namespace RoseCommon::Packet;
using Result = SrvCraftEnhanceReply::CraftEnhancementResult;

namespace Items::craft {
namespace {
constexpr uint16_t max_option = 300;  // past it, a gem option is a gem's own id
constexpr uint16_t full_life = 1000;

struct Out {
  const ItemDef* def;
  uint32_t count;
};

// Where each of `out` goes, in a copy of the bag: onto a stack of it with
// room, else the first free slot of its page. None if one does not fit.
std::optional<std::vector<size_t>> fit(const Registry& registry, std::array<Entity, MAX_ITEMS> items,
                                       const std::vector<Out>& out) {
  // What the copy holds where a planned item lands (it has no entity yet).
  std::map<size_t, std::pair<const ItemDef*, uint32_t>> planned;
  const auto held = [&](size_t slot) -> std::pair<const ItemDef*, uint32_t> {
    if (const auto it = planned.find(slot); it != planned.end()) return it->second;
    if (items[slot] == entt::null) return {nullptr, 0};
    return {&registry.get<ItemDef>(items[slot]), registry.get<Component::Item>(items[slot]).count};
  };
  std::vector<size_t> slots;
  for (const auto& [def, count] : out) {
    const size_t first = page_first(static_cast<ItemType>(def->type));
    std::optional<size_t> found;
    for (size_t slot = first; slot < first + TAB_SIZE && !found; ++slot) {
      const auto [other, has] = held(slot);
      if (def->is_stackable && other && other->type == def->type && other->id == def->id && has + count <= MAX_STACK) {
        found = slot;
      }
    }
    for (size_t slot = first; slot < first + TAB_SIZE && !found; ++slot) {
      if (!held(slot).first) found = slot;
    }
    if (!found) return std::nullopt;
    planned[*found] = {def, held(*found).second + count};
    slots.push_back(*found);
  }
  return slots;
}
}  // namespace

void disassemble(EntitySystem& es, Entity entity, By by, size_t slot, const Battle::Roll& roll) {
  auto& registry = es.registry();
  if (slot < bag_first || slot > bag_last || !may_craft(es, entity, by, disassembly_making)) return;
  auto& items = registry.get<Component::Inventory>(entity).items;
  const auto target = items[slot];
  if (target == entt::null) return;
  const auto& data = es.game_data();
  const auto& def = registry.get<ItemDef>(target);
  auto& item = registry.get<Component::Item>(target);

  Result result = Result::DISASSEMBLE_SUCCESS;
  int64_t cost = 0;
  std::vector<Out> out;
  bool keep = false;  // the target stays, changed
  if (!def.is_stackable && item.hasSocket && item.gemOpt > max_option) {
    const auto* gem = data.item(ItemType::ITEM_ETC_GEM, item.gemOpt);
    const uint16_t gem_quality = gem ? gem->quality : 0;
    const auto comes = disassembly::gem_out(item.gemOpt, gem_quality, below(roll, 100));
    result = comes.what == disassembly::Gem::Back       ? Result::DISASSEMBLE_GEM_SUCCESS
             : comes.what == disassembly::Gem::Degraded ? Result::DISASSEMBLE_GEM_DEGRADED
                                                        : Result::DISASSEMBLE_GEM_LOST;
    if (const auto* back = data.item(ItemType::ITEM_ETC_GEM, comes.id); back && comes.what != disassembly::Gem::Lost) {
      out.push_back({back, 1});
    }
    cost = disassembly::gem_cost(def.quality, gem_quality, by.skill);
    keep = true;
  } else {
    const auto* product = data.product(def.crafting_id);
    if (!product) return;
    const uint8_t durability = def.is_stackable ? 0 : item.durability;
    const uint16_t life = def.is_stackable ? 100 : item.life;
    for (size_t n = 0; n < product->materials.size(); ++n) {
      const auto [number, listed] = product->materials[n];
      const bool raw = n == 0 && product->raw_material != 0;
      if (!raw && number == 0) return;
      const auto* made = raw ? data.item(ItemType::ITEM_ETC, disassembly::raw_material(product->raw_material, def.quality))
                             : data.item(static_cast<uint8_t>(number / 1000), static_cast<uint16_t>(number % 1000));
      const auto count = disassembly::material_count(listed, below(roll, 40), durability, life);
      if (made && count > 0) out.push_back({made, made->is_stackable ? count : 1});
    }
    cost = disassembly::cost(def.quality, by.skill);
    keep = def.is_stackable && item.count > 1;
  }

  // All of it fits, with the target as it is left, or nothing happens.
  auto bag = items;
  if (!keep) bag[slot] = entt::null;
  const auto slots = fit(registry, bag, out);
  if (!slots || !pay(registry, entity, by, cost)) return;

  if (result == Result::DISASSEMBLE_SUCCESS) {
    if (keep) {
      --item.count;
    } else {
      registry.destroy(target);
      items[slot] = entt::null;
    }
  } else {
    item.gemOpt = 0;
  }
  std::vector<size_t> changed;
  for (size_t n = 0; n < out.size(); ++n) {
    const auto at = (*slots)[n];
    const auto [made, count] = out[n];
    if (items[at] != entt::null) {
      registry.get<Component::Item>(items[at]).count += count;
    } else if ((items[at] = es.create_item(static_cast<uint8_t>(made->type), made->id, count)) != entt::null &&
               !made->is_stackable) {
      auto& fresh = registry.get<Component::Item>(items[at]);
      fresh.life = full_life;
      fresh.durability = static_cast<uint8_t>(std::min<uint16_t>(made->durability, UINT8_MAX));
    }
    if (at != slot && std::find(changed.begin(), changed.end(), at) == changed.end()) changed.push_back(at);
  }
  // The gem's reply has the piece first; the rest, the target last.
  if (result == Result::DISASSEMBLE_SUCCESS) {
    changed.push_back(slot);
  } else {
    changed.insert(changed.begin(), slot);
  }
  reply(es, entity, result, changed);
}
}  // namespace Items::craft
