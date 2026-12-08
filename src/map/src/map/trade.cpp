#include "map/trade.h"

#include "components/basic_info.h"
#include "components/client.h"
#include "components/inventory.h"
#include "components/life.h"
#include "components/position.h"
#include "components/shop.h"
#include "components/trade.h"
#include "items/slots.h"
#include "map/trade_exchange.h"
#include "outbox.h"
#include "skills/control.h"
#include "srv_trade.h"
#include "srv_trade_item.h"

#include <algorithm>
#include <cmath>

namespace Trade {
using namespace RoseCommon::Packet;
using State = CliTrade::TradeState;
using Told = SrvTrade::TradeState;

namespace {
constexpr float max_distance = 6000.f;    // MAX_TRADE_DISTANCE, cm
constexpr uint16_t no_exchange = 0x02;    // ITEM_DONT_DROP_EXCHANGE
constexpr auto last_tradeable = RoseCommon::ItemType::ITEM_RIDING;

void tell(Registry& registry, Entity to, Told state, uint16_t target, uint8_t index = 0) {
  auto told = SrvTrade::create(state, target);
  told.set_index(index);
  registry.ctx<Outbox>().send(Outbox::To::Entity, to, std::move(told));
}

uint16_t id_of(const Registry& registry, Entity e) {
  const auto* info = registry.try_get<Component::BasicInfo>(e);
  return info ? info->id : 0;
}

Entity partner(const Registry& registry, Entity e) {
  const auto* trade = registry.try_get<Component::Trade>(e);
  return trade ? trade->partner : entt::null;
}

bool open(const Registry& registry, Entity e) {
  const auto* trade = registry.try_get<Component::Trade>(e);
  return trade && trade->open;
}

// Both in an accepted trade with each other.
bool trading_with(const Registry& registry, Entity a, Entity b) {
  return open(registry, a) && open(registry, b) && partner(registry, a) == b && partner(registry, b) == a;
}

bool alive(const Registry& registry, Entity e) {
  const auto* life = registry.try_get<Component::Life>(e);
  return life && life->hp > 0;
}

// Alive, awake (IsIgnoreSTATUS) and not at its shop.
bool may_trade(const Registry& registry, Entity e) {
  return alive(registry, e) && !Control::is_stopped(registry, e) && !registry.all_of<Component::Shop>(e);
}

bool near_enough(const Registry& registry, Entity a, Entity b) {
  const auto& at = registry.get<Component::Position>(a);
  const auto& other = registry.get<Component::Position>(b);
  return at.map == other.map && std::hypot(at.x - other.x, at.y - other.y) <= max_distance;
}

// Whether `state` from `e` may name `other` out of its view: a refusal or
// withdrawal between the one that asked and the one asked, or a step of the
// trade they have open. Not an ask or an acceptance, which would say where
// `other` is and how it is.
bool dealing_with(const Registry& registry, Entity e, Entity other, State state) {
  switch (state) {
    case State::REJECT:
    case State::CANCEL: return partner(registry, e) == other || partner(registry, other) == e;
    case State::READY:
    case State::NOTREADY:
    case State::DONE:
    case State::NO_SPACE: return trading_with(registry, e, other);
    default: return false;
  }
}

// An offer changed: neither side's done stands. Ready stays (the client
// keeps its own tick until the window closes).
void unconfirm(Registry& registry, Entity changer, Entity other) {
  for (const auto e : {changer, other}) {
    if (auto* trade = registry.try_get<Component::Trade>(e)) trade->done = false;
  }
}

void ask(Registry& registry, Entity me, Entity other, uint16_t target) {
  if (open(registry, me) || registry.all_of<Component::Trade>(other) || !may_trade(registry, other) ||
      !may_trade(registry, me)) {
    return tell(registry, me, Told::BUSY, target);
  }
  if (!near_enough(registry, me, other)) return tell(registry, me, Told::TOO_FAR, target);
  registry.emplace_or_replace<Component::Trade>(me, Component::Trade{.partner = other});
  tell(registry, other, Told::REQUEST, id_of(registry, me));
}

void accept(Registry& registry, Entity me, Entity other, uint16_t target) {
  const bool asked = partner(registry, other) == me && !open(registry, other);
  if (!asked || open(registry, me)) return tell(registry, me, Told::CANCEL, target);
  const auto refuse = [&](Told why) {
    registry.remove<Component::Trade>(other);
    tell(registry, me, why, target);
    tell(registry, other, why, id_of(registry, me));
  };
  if (!may_trade(registry, me) || !may_trade(registry, other)) return refuse(Told::BUSY);
  if (!near_enough(registry, me, other)) return refuse(Told::TOO_FAR);
  registry.emplace_or_replace<Component::Trade>(me, Component::Trade{.partner = other, .open = true});
  registry.emplace_or_replace<Component::Trade>(other, Component::Trade{.partner = me, .open = true});
  tell(registry, other, Told::ACCEPT, id_of(registry, me));
}

// A step of the open trade: ready, not ready, done, or no room for an offer.
void step(EntitySystem& es, Entity me, Entity other, const CliTrade& request) {
  auto& registry = es.registry();
  if (!trading_with(registry, me, other)) return;
  auto& mine = registry.get<Component::Trade>(me);
  auto& theirs = registry.get<Component::Trade>(other);
  const auto forward = [&] {
    tell(registry, other, static_cast<Told>(request.get_state()), id_of(registry, me), request.get_index());
  };
  switch (request.get_state()) {
    case State::READY: mine.ready = true; return forward();
    case State::NOTREADY:
      mine.ready = mine.done = false;
      theirs.done = false;
      return forward();
    case State::DONE:
      mine.done = true;
      // To the other's client DONE means it is over: nothing until the swap.
      if (!(mine.ready && theirs.ready && theirs.done)) return;
      // Still close, and still free to: or it is off.
      if (!near_enough(registry, me, other) || !may_trade(registry, me) || !may_trade(registry, other)) {
        tell(registry, me, Told::CANCEL, request.get_target());
        return end(registry, me);
      }
      return exchange(es, me, other);
    default: {
      // The other's offer in that slot is out: once for each offer, however
      // often it is sent.
      const size_t slot = request.get_index();
      if (slot >= Component::Trade::slots || !theirs.offers[slot]) return;
      theirs.offers[slot].reset();
      forward();
      return unconfirm(registry, other, me);
    }
  }
}

// An item from the bag for trade slot `slot`; none if it may not be.
std::optional<Component::Trade::Offer> item_offer(const Registry& registry, Entity me, const Component::Trade& trade,
                                                  size_t slot, const CliTradeItem& request) {
  const size_t from = request.get_index();
  // Each bag slot once, each trade slot filled once.
  const bool taken = std::ranges::any_of(
      trade.offers, [from](const auto& o) { return o && o->item != entt::null && o->slot == from; });
  if (!Items::is_bag_slot(from) || taken || trade.offers[slot]) return std::nullopt;
  const auto held = registry.get<Component::Inventory>(me).items[from];
  if (held == entt::null) return std::nullopt;
  const auto& def = registry.get<RoseCommon::ItemDef>(held);
  if (def.type > last_tradeable || (def.usage & no_exchange)) return std::nullopt;
  const auto& item = registry.get<Component::Item>(held);
  return Component::Trade::Offer{.slot = from, .item = held, .shown = item,
                                 .count = def.is_stackable ? std::min(request.get_amount(), item.count) : 1};
}

SrvTradeItem::Item shown(const EntitySystem& es, const std::optional<Component::Trade::Offer>& offer) {
  SrvTradeItem::Item item{};
  if (!offer) return item;
  if (offer->item == entt::null) {
    SrvTradeItem::Header header{};
    header.set_type(RoseCommon::ItemType::ZULY);
    item.set_header(header);
  } else {
    item = es.item_to_item<SrvTradeItem>(offer->item);
    if (!es.registry().get<RoseCommon::ItemDef>(offer->item).is_stackable) return item;
  }
  SrvTradeItem::Data data{};
  data.set_count(offer->count);
  item.set_data(data);
  return item;
}
}  // namespace

void request(EntitySystem& es, Entity me, const CliTrade& request) {
  auto& registry = es.registry();
  const auto target = request.get_target();
  const auto state = request.get_state();
  // A player it can see, or one it deals with who may have walked off since,
  // for what goes on between them only. Anyone else is nobody.
  auto other = es.get_entity_from_id(target);
  if (other == me || !registry.valid(other) || !registry.all_of<Component::Client>(other) ||
      !(dealing_with(registry, me, other, state) || es.get_entity_in_view(me, target) == other)) {
    // An open trade stays: dropping one side would leave the partner in half
    // a trade.
    if (!open(registry, me)) registry.remove<Component::Trade>(me);
    return tell(registry, me, Told::INVALID_TARGET, target);
  }
  switch (state) {
    case State::REQUEST: return ask(registry, me, other, target);
    case State::ACCEPT: return accept(registry, me, other, target);
    case State::REJECT:
    case State::CANCEL:
      if (partner(registry, other) == me) registry.remove<Component::Trade>(other);
      registry.remove<Component::Trade>(me);
      return tell(registry, other, state == State::REJECT ? Told::REJECT : Told::CANCEL, id_of(registry, me));
    case State::READY:
    case State::NOTREADY:
    case State::DONE:
    case State::NO_SPACE: return step(es, me, other, request);
    default: return;
  }
}

void offer(EntitySystem& es, Entity me, const CliTradeItem& request) {
  auto& registry = es.registry();
  const size_t slot = request.get_slot();
  const auto other = partner(registry, me);
  if (slot >= Component::Trade::slots || !trading_with(registry, me, other) || !alive(registry, me)) return;
  auto& trade = registry.get<Component::Trade>(me);
  // Nothing changes once ready.
  if (trade.ready || trade.done) return;
  std::optional<Component::Trade::Offer> made;
  if (request.get_amount() == 0) {
    // Taken back.
  } else if (slot == Component::Trade::money_slot) {
    // What it has, if less.
    const auto money = std::min<int64_t>(request.get_amount(), registry.get<Component::Inventory>(me).zuly);
    if (money > 0) made = Component::Trade::Offer{.count = static_cast<uint32_t>(money)};
  } else if (!(made = item_offer(registry, me, trade, slot, request))) {
    return;
  }
  trade.offers[slot] = made;
  registry.ctx<Outbox>().send(Outbox::To::Entity, other,
                              SrvTradeItem::create(static_cast<uint8_t>(slot), shown(es, trade.offers[slot])));
  unconfirm(registry, me, other);
}

void end(Registry& registry, Entity me) {
  const auto other = partner(registry, me);
  if (!registry.all_of<Component::Trade>(me)) return;
  registry.remove<Component::Trade>(me);
  if (!registry.valid(other) || partner(registry, other) != me) return;
  registry.remove<Component::Trade>(other);
  tell(registry, other, Told::CANCEL, id_of(registry, me));
}

}  // namespace Trade
