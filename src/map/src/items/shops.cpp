#include "items/shops.h"

#include "cli_shop_buysell_reply.h"
#include "components/basic_info.h"
#include "components/destination.h"
#include "components/inventory.h"
#include "components/position.h"
#include "components/target.h"
#include "components/trade.h"
#include "components/wishlist.h"
#include "items/shop_wire.h"
#include "items/slots.h"
#include "outbox.h"
#include "riding/riding.h"
#include "skills/casting.h"
#include "skills/control.h"
#include "srv_shop_close.h"
#include "srv_shop_list_reply.h"
#include "srv_shop_open.h"

#include <algorithm>
#include <atomic>
#include <cmath>

namespace Shops {
using namespace RoseCommon::Packet;

namespace {
constexpr size_t max_slots = 31;          // MAX_P_STORE_ITEM_SLOT: fewer than this each
constexpr size_t title_bytes = 50;        // MAX_USER_TITLE
constexpr float shop_reach = 10000.f;     // cm: how far a customer deals from
constexpr uint8_t no_exchange = 0x02;     // ITEM_DONT_DROP_EXCHANGE
std::atomic<uint64_t> openings{0};

// A sale of the item in bag slot `offer.index`, if it holds what is named
// and may be traded: the count asked when less than it has, else all.
std::optional<Component::Shop::Sale> sale(const Registry& registry, Entity owner, const CliShopOpen::ShopItem& offer) {
  const size_t slot = offer.get_index();
  if (!Items::is_bag_slot(slot)) return std::nullopt;
  const auto held = registry.get<Component::Inventory>(owner).items[slot];
  if (held == entt::null) return std::nullopt;
  const auto& def = registry.get<RoseCommon::ItemDef>(held);
  const auto named = Shops::named(offer.get_item());
  if (def.type != named.type || def.id != named.id || !tradeable(def)) return std::nullopt;
  const auto& item = registry.get<Component::Item>(held);
  const auto count = def.is_stackable && named.count < item.count ? named.count : item.count;
  if (count == 0) return std::nullopt;
  return Component::Shop::Sale{.slot = slot, .item = held, .listed = item, .count = count, .price = offer.get_price()};
}

// The wants that may be asked: a wishlist slot, an item that may be traded,
// up to a stack; not the same item at two prices (sold at the dearer).
std::vector<Component::Shop::Want> wants(const GameData& data, const std::vector<CliShopOpen::ShopItem>& asked) {
  std::vector<Component::Shop::Want> found;
  for (const auto& offer : asked) {
    const auto n = named(offer.get_item());
    const auto* def = data.item(n.type, n.id);
    if (!def || offer.get_index() >= max_slots || !tradeable(*def)) continue;
    const bool twice = std::ranges::any_of(found, [&](const auto& w) {
      return w.type == n.type && w.id == n.id && w.price != offer.get_price();
    });
    if (twice || (def->is_stackable && n.count == 0)) continue;
    found.push_back({.wish_slot = offer.get_index(),
                     .type = n.type,
                     .id = n.id,
                     .stacks = def->is_stackable,
                     .least = n.stats,
                     .count = def->is_stackable ? std::min(n.count, RoseCommon::MAX_STACK) : 1,
                     .price = offer.get_price()});
  }
  return found;
}

void cancelled(Registry& registry, Entity to, uint16_t id) {
  registry.ctx<Outbox>().send(Outbox::To::Entity, to, CliShopBuysellReply::create(id, CliShopBuysellReply::CANCELLED, 0));
}
}  // namespace

bool tradeable(const RoseCommon::ItemDef& def) {
  return def.type <= RoseCommon::ItemType::ITEM_RIDING && !(def.usage & no_exchange);
}

Entity owner_near(const EntitySystem& es, Entity customer, uint16_t id) {
  const auto owner = es.get_entity_in_view(customer, id);
  const auto& registry = es.registry();
  if (owner == entt::null || !registry.all_of<Component::Shop>(owner)) return entt::null;
  const auto& at = registry.get<Component::Position>(owner);
  const auto& me = registry.get<Component::Position>(customer);
  return std::hypot(at.x - me.x, at.y - me.y) <= shop_reach ? owner : entt::null;
}

void set_wish(EntitySystem& es, Entity entity, const CliWishlistAdd& request) {
  if (request.get_index() >= RoseCommon::MAX_WISHLIST) return;
  auto& registry = es.registry();
  const auto n = named(request.get_item());
  const auto* def = es.game_data().item(n.type, n.id);
  if (n.type != 0 && !def) return;
  auto& slot = registry.get<Component::Wishlist>(entity).items[request.get_index()];
  if (slot != entt::null) registry.destroy(slot);
  slot = entt::null;
  if (n.type == 0) return;
  slot = es.create_item(n.type, n.id, def->is_stackable ? std::clamp<uint32_t>(n.count, 1, RoseCommon::MAX_STACK) : 1);
  if (slot != entt::null && !def->is_stackable) {
    auto& item = registry.get<Component::Item>(slot);
    const auto count = item.count;
    item = n.stats;
    item.count = count;
  }
}

void open(EntitySystem& es, Entity entity, const CliShopOpen& request) {
  auto& registry = es.registry();
  const auto* trade = registry.try_get<Component::Trade>(entity);
  if (Casting::is_casting(registry, entity) || Control::is_stopped(registry, entity) || (trade && trade->open) ||
      Riding::riding(registry, entity)) {
    return;
  }
  const auto sells = request.get_sell_items();
  const auto asked = request.get_wish_items();
  if (sells.size() >= max_slots || asked.size() >= max_slots) return;
  Component::Shop shop;
  shop.title = request.get_title().substr(0, title_bytes);
  for (const auto& offer : sells) shop.sales.push_back(sale(registry, entity, offer));
  shop.wants = wants(es.game_data(), asked);
  shop.opened = ++openings;
  // It stands where it is: no walk, no target, no cast.
  registry.remove<Component::Destination, Component::Target, Component::Casting>(entity);
  auto shown = SrvShopOpen::create(registry.get<Component::BasicInfo>(entity).id, shop.title);
  shown.set_skin(shop.skin);
  registry.emplace_or_replace<Component::Shop>(entity, std::move(shop));
  registry.ctx<Outbox>().send(Outbox::To::Nearby, entity, std::move(shown));
}

void close(EntitySystem& es, Entity entity, const CliShopClose&) { end(es.registry(), entity); }

void end(Registry& registry, Entity entity) {
  if (!registry.all_of<Component::Shop>(entity)) return;
  registry.remove<Component::Shop>(entity);
  registry.ctx<Outbox>().send(Outbox::To::Nearby, entity,
                              SrvShopClose::create(registry.get<Component::BasicInfo>(entity).id));
}

void list(EntitySystem& es, Entity entity, const CliShopListReq& request) {
  auto& registry = es.registry();
  const auto owner = owner_near(es, entity, request.get_id());
  if (owner == entt::null) return cancelled(registry, entity, request.get_id());
  const auto& shop = registry.get<Component::Shop>(owner);
  registry.emplace_or_replace<Component::ShopSeen>(entity, Component::ShopSeen{owner, shop.opened});
  std::vector<SrvShopListReply::ShopListItem> items;
  for (size_t n = 0; n < shop.sales.size(); ++n) {
    if (const auto& s = shop.sales[n]) {
      SrvShopListReply::ShopListItem row{};
      row.set_index(static_cast<uint8_t>(n)).set_item(shown<SrvShopListReply>(es, s->item, s->count)).set_price(s->price);
      items.push_back(row);
    }
  }
  const auto sold = items.size();
  // Only what the owner has the money for.
  const auto money = registry.get<Component::Inventory>(owner).zuly;
  for (const auto& w : shop.wants) {
    if (money < w.price) continue;
    SrvShopListReply::ShopListItem row{};
    row.set_index(w.wish_slot).set_item(shown<SrvShopListReply>(w)).set_price(w.price);
    items.push_back(row);
  }
  auto reply = SrvShopListReply::create(static_cast<uint8_t>(sold), static_cast<uint8_t>(items.size() - sold));
  reply.set_items(items);
  registry.ctx<Outbox>().send(Outbox::To::Entity, entity, std::move(reply));
}

}  // namespace Shops
