#include "items/shops.h"

#include "cli_shop_buysell_reply.h"
#include "components/inventory.h"
#include "components/item.h"
#include "components/shop.h"
#include "components/trade.h"
#include "items/bag.h"
#include "items/shop_wire.h"
#include "items/slots.h"
#include "outbox.h"
#include "srv_set_money_and_item.h"

#include <algorithm>
#include <tuple>

namespace Shops {
using namespace RoseCommon::Packet;
using Result = CliShopBuysellReply::ShopBuySellResult;

namespace {
// What one buy or sell did.
struct Deal {
  Result result;
  std::vector<CliShopBuysellReply::ShopBuySellItem> shop_slots;  // as they now are
  std::vector<size_t> owner_slots;
  std::vector<size_t> customer_slots;
};

bool same(const Component::Item& a, const Component::Item& b) {
  const auto stats = [](const Component::Item& i) {
    return std::tie(i.refine, i.durability, i.life, i.gemOpt, i.hasSocket, i.isAppraised);
  };
  return stats(a) == stats(b);
}

CliShopBuysellReply::ShopBuySellItem slot_shown(uint8_t index, const CliShopBuysellReply::Item& item = {}) {
  CliShopBuysellReply::ShopBuySellItem row{};
  row.set_index(index).set_item(item);
  return row;
}

// `count` of `from`'s item in bag slot `slot` into `to`'s bag, `price` the
// other way; false (nothing moved) without the money or the room.
bool move(EntitySystem& es, Entity from, size_t slot, Entity to, uint32_t count, int64_t price, size_t& placed) {
  auto& registry = es.registry();
  auto& giver = registry.get<Component::Inventory>(from);
  auto& taker = registry.get<Component::Inventory>(to);
  const auto held = giver.items[slot];
  const auto& def = registry.get<RoseCommon::ItemDef>(held);
  auto& item = registry.get<Component::Item>(held);
  if (taker.zuly < price) return false;
  const auto room = Items::room_for(registry, to, def, count);
  if (!room) return false;
  // Part of a stack is a new one.
  const bool whole = !def.is_stackable || count >= item.count;
  const auto moving = whole ? held : es.create_item(static_cast<uint8_t>(def.type), def.id, count);
  if (moving == entt::null) return false;
  if (whole) {
    giver.items[slot] = entt::null;
  } else {
    item.count -= count;
  }
  if (auto& there = taker.items[*room]; there == entt::null) {
    there = moving;
  } else {
    registry.get<Component::Item>(there).count += count;
    registry.destroy(moving);
  }
  taker.zuly -= price;
  giver.zuly += price;
  placed = *room;
  return true;
}

Deal bought(EntitySystem& es, Component::Shop& shop, Entity owner, Entity buyer, const CliShopBuyReq& request) {
  auto& registry = es.registry();
  Deal deal{Result::BUY_ALL, {}, {}, {}};
  for (const auto& asked : request.get_items()) {
    const size_t index = asked.get_index();
    if (index >= shop.sales.size() || !shop.sales[index]) {
      deal.result = Result::BUY_PARTIAL;
      continue;
    }
    auto& sale = *shop.sales[index];
    const auto held = registry.get<Component::Inventory>(owner).items[sale.slot];
    if (held != sale.item) continue;
    const auto& def = registry.get<RoseCommon::ItemDef>(held);
    const auto& item = registry.get<Component::Item>(held);
    const auto wanted = named(asked.get_item());
    // The very item listed, unchanged since (a stack: of that kind).
    if (wanted.type != def.type || wanted.id != def.id || (!def.is_stackable && !same(item, sale.listed))) continue;
    uint32_t count = 1;
    if (def.is_stackable) {
      const auto left = std::min(sale.count, item.count);
      if (wanted.count > left) deal.result = Result::BUY_PARTIAL;
      count = std::min(wanted.count, left);
    }
    if (count == 0) continue;
    size_t placed = 0;
    if (!move(es, owner, sale.slot, buyer, count, int64_t{sale.price} * count, placed)) continue;
    deal.owner_slots.push_back(sale.slot);
    deal.customer_slots.push_back(placed);
    sale.count -= count;
    if (!def.is_stackable || sale.count == 0) {
      shop.sales[index].reset();
      deal.shop_slots.push_back(slot_shown(static_cast<uint8_t>(index)));
    } else {
      deal.shop_slots.push_back(slot_shown(static_cast<uint8_t>(index), shown<CliShopBuysellReply>(es, held, sale.count)));
    }
  }
  return deal;
}

// Equipment sold to a want: not broken, a socket if one is wanted, at least
// the durability and grade wanted, the option wanted if any.
bool good_enough(const Component::Item& held, const Component::Item& least) {
  return held.life > 0 && (!least.hasSocket || held.hasSocket) && held.durability >= least.durability &&
         held.refine >= least.refine && (least.gemOpt == 0 || least.gemOpt == held.gemOpt);
}

Deal sold(EntitySystem& es, Component::Shop& shop, Entity owner, Entity seller, const CliShopSellReq& request) {
  auto& registry = es.registry();
  Deal deal{Result::SELL_ALL, {}, {}, {}};
  for (const auto& offered : request.get_items()) {
    const auto wish = offered.get_wishlist_index();
    const auto at = std::ranges::find(shop.wants, wish, &Component::Shop::Want::wish_slot);
    if (at == shop.wants.end()) continue;
    // From the bag only: not what is worn, loaded or mounted.
    const size_t slot = offered.get_inventory_index();
    if (!Items::is_bag_slot(slot)) continue;
    const auto held = registry.get<Component::Inventory>(seller).items[slot];
    if (held == entt::null) continue;
    const auto& def = registry.get<RoseCommon::ItemDef>(held);
    const auto& item = registry.get<Component::Item>(held);
    const auto n = named(offered.get_item());
    if (def.type != at->type || def.id != at->id || n.type != at->type || n.id != at->id) continue;
    uint32_t count = 1;
    if (def.is_stackable) {
      count = n.count;
      if (count > at->count) {
        count = at->count;
        deal.result = Result::SELL_PARTIAL;
      }
      if (count > item.count) continue;
    } else if (!good_enough(item, at->least)) {
      continue;
    }
    if (count == 0) continue;
    size_t placed = 0;
    if (!move(es, seller, slot, owner, count, int64_t{at->price} * count, placed)) continue;
    deal.owner_slots.push_back(placed);
    deal.customer_slots.push_back(slot);
    at->count -= count;
    if (!at->stacks || at->count == 0) {
      shop.wants.erase(at);
      deal.shop_slots.push_back(slot_shown(wish));
    } else {
      deal.shop_slots.push_back(slot_shown(wish, shown<CliShopBuysellReply>(*at)));
    }
  }
  return deal;
}

void money_and_items(EntitySystem& es, Entity who, std::vector<size_t> slots) {
  std::ranges::sort(slots);
  slots.erase(std::unique(slots.begin(), slots.end()), slots.end());
  const auto& inventory = es.registry().get<Component::Inventory>(who);
  auto told = SrvSetMoneyAndItem::create(inventory.zuly);
  for (const auto slot : slots) {
    SrvSetMoneyAndItem::IndexAndItem item{};
    item.set_index(static_cast<uint8_t>(slot));
    item.set_item(es.item_to_item<SrvSetMoneyAndItem>(inventory.items[slot]));
    told.add_items(item);
  }
  es.registry().ctx<Outbox>().send(Outbox::To::Entity, who, std::move(told));
}

// A buy or a sell with the shop `id` names, on the list the customer last
// saw: both sides told what changed, and saved at once.
template <class Request, class Deals>
void deal(EntitySystem& es, Entity customer, const Request& request, Deals&& deals) {
  auto& registry = es.registry();
  const auto* trade = registry.try_get<Component::Trade>(customer);
  if (trade && trade->open) return;
  const auto id = request.get_id();
  const auto owner = owner_near(es, customer, id);
  const auto* seen = registry.try_get<Component::ShopSeen>(customer);
  // Not one's own, and only on the list it was shown: not one from before
  // the owner opened again, at other prices.
  if (owner == entt::null || owner == customer || !seen || seen->owner != owner ||
      seen->opened != registry.get<Component::Shop>(owner).opened) {
    registry.ctx<Outbox>().send(Outbox::To::Entity, customer,
                                CliShopBuysellReply::create(id, CliShopBuysellReply::CANCELLED, 0));
    return;
  }
  const auto done = deals(es, registry.get<Component::Shop>(owner), owner, customer, request);
  for (const auto& [who, slots] : {std::pair{owner, done.owner_slots}, std::pair{customer, done.customer_slots}}) {
    if (!slots.empty()) money_and_items(es, who, slots);
    if (who != customer && done.shop_slots.empty()) continue;
    auto reply = CliShopBuysellReply::create(id, done.result, static_cast<uint8_t>(done.shop_slots.size()));
    reply.set_items(done.shop_slots);
    registry.ctx<Outbox>().send(Outbox::To::Entity, who, std::move(reply));
  }
  if (!done.owner_slots.empty()) {
    es.save_character(owner);
    es.save_character(customer);
  }
}
}  // namespace

void buy(EntitySystem& es, Entity entity, const CliShopBuyReq& request) { deal(es, entity, request, bought); }

void sell(EntitySystem& es, Entity entity, const CliShopSellReq& request) { deal(es, entity, request, sold); }

}  // namespace Shops
