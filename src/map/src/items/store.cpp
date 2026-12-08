#include "items/store.h"

#include "components/basic_info.h"
#include "components/faction.h"
#include "components/inventory.h"
#include "components/item.h"
#include "components/npc.h"
#include "components/position.h"
#include "entity_system.h"
#include "items/bag.h"
#include "items/economy.h"
#include "logconsole.h"
#include "outbox.h"

#include "srv_set_money_and_item.h"
#include "srv_store_trade_reply.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <vector>

using namespace RoseCommon::Packet;
using Result = SrvStoreTradeReply::StoreTradeResult;

namespace Items {
namespace {
constexpr uint8_t columns = 48;            // STORE_ITEM's columns: what one tab holds
constexpr uint8_t no_sell = 0x01;          // ITEM_DONT_SELL
constexpr uint8_t last_sellable = RoseCommon::ItemType::ITEM_RIDING;
constexpr uint16_t new_life = 1000;        // MAX_ITEM_LIFE
constexpr size_t first_bag_slot = RoseCommon::EquippedPosition::MAX_EQUIP_ITEMS;

// What one buy is: the item of its tab and column, and how many.
struct Wanted {
  const RoseCommon::ItemDef* def;
  uint32_t count;
};

std::vector<Wanted> wanted(const CliStoreTradeReq& trade, const GameData::NpcStore& store, const GameData& data) {
  std::vector<Wanted> found;
  for (const auto& buy : trade.get_buys()) {
    if (buy.get_col_id() >= columns || buy.get_tab_id() >= store.tabs.size()) continue;
    const auto row = store.tabs[buy.get_tab_id()];
    const auto code = row ? data.store_item(row, buy.get_col_id()) : 0;
    const auto* def = code ? data.item(static_cast<uint8_t>(code / 1000), static_cast<uint16_t>(code % 1000)) : nullptr;
    if (!def) continue;
    // A stack of up to 999 of what stacks; anything else one at a time.
    if (!def->is_stackable) {
      found.push_back({def, 1});
    } else if (buy.get_amount() != 0) {
      found.push_back({def, std::min<uint32_t>(buy.get_amount(), RoseCommon::MAX_STACK)});
    }
  }
  return found;
}

// Sells each item the store takes, for what it pays; the slots that changed.
void sell(EntitySystem& es, Entity entity, const CliStoreTradeReq& trade, std::vector<size_t>& changed) {
  auto& registry = es.registry();
  auto& inventory = registry.get<Component::Inventory>(entity);
  for (const auto& sold : trade.get_sells()) {
    const size_t slot = sold.get_inventory_idx();
    if (slot < first_bag_slot || slot >= inventory.items.size()) continue;
    const auto held = inventory.items[slot];
    if (held == entt::null || sold.get_amount() == 0) continue;
    const auto& def = registry.get<RoseCommon::ItemDef>(held);
    if (def.type > last_sellable || (def.usage & no_sell)) continue;
    auto& item = registry.get<Component::Item>(held);
    const uint32_t count = def.is_stackable ? std::min<uint32_t>(sold.get_amount(), item.count) : 1;
    inventory.zuly += sell_price(item, def, es.game_data()) * count;
    if (count < item.count) {
      item.count -= count;
    } else {
      inventory.items[slot] = entt::null;
      registry.destroy(held);
    }
    changed.push_back(slot);
  }
}

// Buys each item in turn while the money lasts, or in a union's store
// (`union_no`) its points (each item's ITEM_TRADE_UNIONPOINT); why it
// stopped short.
std::optional<Result> buy(EntitySystem& es, Entity entity, const std::vector<Wanted>& buys, uint16_t union_no,
                          std::vector<size_t>& changed) {
  auto& registry = es.registry();
  auto& inventory = registry.get<Component::Inventory>(entity);
  auto& faction = registry.get<Component::Faction>(entity);
  for (const auto& [def, count] : buys) {
    if (union_no != 0) {
      if (int64_t{def->crafting_difficulty} * count > faction.points[union_no - 1]) return Result::NO_POINTS;
    } else if (buy_price(*def) * count > inventory.zuly) {
      return Result::NO_MONEY;
    }
    // No room on its page: not bought, nothing paid.
    const auto slot = room_for(registry, entity, *def, count);
    if (!slot) continue;
    if (const auto stack = inventory.items[*slot]; stack != entt::null) {
      registry.get<Component::Item>(stack).count += count;
    } else {
      const auto made = es.create_item(def->type, def->id, count);
      if (made == entt::null) continue;
      if (!def->is_stackable) {
        auto& item = registry.get<Component::Item>(made);
        item.life = new_life;
        item.durability = static_cast<uint8_t>(std::min<uint16_t>(def->durability, UINT8_MAX));
      }
      inventory.items[*slot] = made;
    }
    if (union_no != 0) {
      faction.points[union_no - 1] -= static_cast<uint16_t>(def->crafting_difficulty * count);
    } else {
      inventory.zuly -= buy_price(*def) * count;
    }
    changed.push_back(*slot);
  }
  return std::nullopt;
}
}  // namespace

void store_trade(EntitySystem& es, Entity entity, const CliStoreTradeReq& trade) {
  auto& registry = es.registry();
  auto& outbox = registry.ctx<Outbox>();
  if (trade.get_buys().size() > deal_window || trade.get_sells().size() > deal_window) {
    if (auto logger = Core::CLog::GetLogger(Core::log_type::GENERAL).lock()) {
      logger->warn("[Packet Injection] store trade of {} buys and {} sells from {}", trade.get_buys().size(),
                   trade.get_sells().size(), registry.get<Component::BasicInfo>(entity).name);
    }
    return;
  }
  const auto refuse = [&](Result result) { outbox.send(Outbox::To::Entity, entity, SrvStoreTradeReply::create(result)); };
  if (trade.get_economy_time() != economy_time) return refuse(Result::PRICE_DIFF);
  // Only one in view: a union's, or too far, would say a townsperson
  // further off is there.
  const auto npc = es.get_entity_in_view(entity, trade.get_npc_id());
  const auto* who = npc == entt::null ? nullptr : registry.try_get<Component::Npc>(npc);
  const auto& data = es.game_data();
  const auto store = who ? data.npc_stores.find(who->id) : data.npc_stores.end();
  if (store == data.npc_stores.end()) return refuse(Result::INVALID_NPC);
  // A union's store sells only to its members (NPC_UNION_NO).
  const auto union_no = store->second.union_no;
  if (union_no != 0 && (union_no > Component::Faction{}.points.size() ||
                        union_no != registry.get<Component::Faction>(entity).id)) {
    return refuse(Result::INVALID_UNION);
  }
  const auto& at = registry.get<Component::Position>(npc);
  const auto& me = registry.get<Component::Position>(entity);
  if (std::hypot(at.x - me.x, at.y - me.y) > trade_reach) return refuse(Result::TOO_FAR);

  std::vector<size_t> changed;
  sell(es, entity, trade, changed);
  const auto stopped = buy(es, entity, wanted(trade, store->second, data), union_no, changed);
  std::sort(changed.begin(), changed.end());
  changed.erase(std::unique(changed.begin(), changed.end()), changed.end());

  const auto& inventory = registry.get<Component::Inventory>(entity);
  auto told = SrvSetMoneyAndItem::create(inventory.zuly);
  for (const auto slot : changed) {
    SrvSetMoneyAndItem::IndexAndItem item;
    item.set_index(static_cast<uint8_t>(slot));
    item.set_item(es.item_to_item<SrvSetMoneyAndItem>(inventory.items[slot]));
    told.add_items(item);
  }
  if (stopped) refuse(*stopped);
  outbox.send(Outbox::To::Entity, entity, std::move(told));
}

}  // namespace Items
