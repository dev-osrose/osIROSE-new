#include "map/trade_exchange.h"

#include "components/basic_info.h"
#include "components/inventory.h"
#include "components/item.h"
#include "components/trade.h"
#include "items/bag.h"
#include "outbox.h"
#include "srv_set_money_and_item.h"
#include "srv_trade.h"

#include <algorithm>
#include <map>
#include <tuple>

namespace Trade {
using namespace RoseCommon::Packet;

namespace {
constexpr size_t slots = Component::Trade::slots;
using Offers = std::array<std::optional<Component::Trade::Offer>, slots>;
using Places = std::array<size_t, slots>;
using Moving = std::array<Entity, slots>;

bool same(const Component::Item& a, const Component::Item& b) {
  const auto fields = [](const Component::Item& i) {
    return std::tie(i.refine, i.durability, i.life, i.gemOpt, i.hasSocket, i.isAppraised);
  };
  return fields(a) == fields(b);
}

bool stacks(const Registry& registry, Entity item) { return registry.get<RoseCommon::ItemDef>(item).is_stackable; }

// It still has all it offers, as it was shown: the very item, unchanged.
bool still_has(const Registry& registry, Entity who, const Offers& offers) {
  const auto& inventory = registry.get<Component::Inventory>(who);
  return std::ranges::all_of(offers, [&](const auto& o) {
    if (!o) return true;
    if (o->item == entt::null) return inventory.zuly >= o->count;
    if (!registry.valid(o->item) || inventory.items[o->slot] != o->item) return false;
    const auto& item = registry.get<Component::Item>(o->item);
    return stacks(registry, o->item) ? item.count >= o->count : same(item, o->shown);
  });
}

// Where each item of `theirs` goes in `who`'s bag once its own offers are
// out (a stack of the same with room, else its page's first free slot);
// none if there is no room for all.
std::optional<Places> places(const Registry& registry, Entity who, const Offers& mine, const Offers& theirs) {
  auto items = registry.get<Component::Inventory>(who).items;
  std::map<Entity, uint32_t> counts;  // of stacks as they will be
  const auto count = [&](Entity e) {
    const auto it = counts.find(e);
    return it != counts.end() ? it->second : registry.get<Component::Item>(e).count;
  };
  for (const auto& o : mine) {
    if (!o || o->item == entt::null) continue;
    if (stacks(registry, o->item) && count(o->item) > o->count) {
      counts[o->item] = count(o->item) - o->count;
    } else {
      items[o->slot] = entt::null;
    }
  }
  Places at{};
  for (size_t i = 0; i < slots; ++i) {
    const auto& o = theirs[i];
    if (!o || o->item == entt::null) continue;
    const auto& def = registry.get<RoseCommon::ItemDef>(o->item);
    const size_t first = Items::page_first(def.type);
    std::optional<size_t> slot;
    for (size_t s = first; s < first + RoseCommon::TAB_SIZE; ++s) {
      const auto held = items[s];
      if (held == entt::null) {
        if (!slot) slot = s;
        continue;
      }
      const auto& kind = registry.get<RoseCommon::ItemDef>(held);
      if (def.is_stackable && kind.type == def.type && kind.id == def.id &&
          count(held) + o->count <= RoseCommon::MAX_STACK) {
        slot = s;
        break;
      }
    }
    if (!slot) return std::nullopt;
    // The item stands in for what will come; a stack grows.
    auto& held = items[*slot];
    if (held == entt::null) {
      held = o->item;
      counts[held] = o->count;
    } else {
      counts[held] = count(held) + o->count;
    }
    at[i] = *slot;
  }
  return at;
}

// Takes what `who` offers out of it: by trade slot, what goes over (the
// item itself, or what is split off a stack).
Moving take(EntitySystem& es, Entity who, const Offers& offers, std::vector<size_t>& changed) {
  auto& registry = es.registry();
  auto& inventory = registry.get<Component::Inventory>(who);
  Moving moving;
  moving.fill(entt::null);
  for (size_t i = 0; i < slots; ++i) {
    const auto& o = offers[i];
    if (!o) continue;
    if (o->item == entt::null) {
      inventory.zuly -= o->count;
      continue;
    }
    auto& item = registry.get<Component::Item>(o->item);
    if (stacks(registry, o->item) && item.count > o->count) {
      item.count -= o->count;
      const auto& def = registry.get<RoseCommon::ItemDef>(o->item);
      moving[i] = es.create_item(def.type, def.id, o->count);
    } else {
      inventory.items[o->slot] = entt::null;
      moving[i] = o->item;
    }
    changed.push_back(o->slot);
  }
  return moving;
}

// Puts what the other gave in `who`, where `places` found room.
void put(Registry& registry, Entity who, const Offers& theirs, const Moving& moving, const Places& at,
         std::vector<size_t>& changed) {
  auto& inventory = registry.get<Component::Inventory>(who);
  for (size_t i = 0; i < slots; ++i) {
    const auto& o = theirs[i];
    if (!o) continue;
    if (o->item == entt::null) {
      inventory.zuly += o->count;
      continue;
    }
    auto& held = inventory.items[at[i]];
    if (held == entt::null) {
      held = moving[i];
    } else {
      registry.get<Component::Item>(held).count += o->count;
      registry.destroy(moving[i]);
    }
    changed.push_back(at[i]);
  }
}

void tell(Registry& registry, Entity to, SrvTrade::TradeState state, Entity other) {
  registry.ctx<Outbox>().send(Outbox::To::Entity, to,
                              SrvTrade::create(state, registry.get<Component::BasicInfo>(other).id));
}
}  // namespace

void exchange(EntitySystem& es, Entity a, Entity b) {
  auto& registry = es.registry();
  const auto from_a = registry.get<Component::Trade>(a).offers;
  const auto from_b = registry.get<Component::Trade>(b).offers;
  registry.remove<Component::Trade>(a);
  registry.remove<Component::Trade>(b);
  const bool held = still_has(registry, a, from_a) && still_has(registry, b, from_b);
  const auto to_a = held ? places(registry, a, from_a, from_b) : std::nullopt;
  const auto to_b = held ? places(registry, b, from_b, from_a) : std::nullopt;
  // Gone since, or no room (the original dropped what did not fit): off.
  if (!to_a || !to_b) {
    tell(registry, a, SrvTrade::CANCEL, b);
    return tell(registry, b, SrvTrade::CANCEL, a);
  }
  std::vector<size_t> changed_a, changed_b;
  const auto moving_a = take(es, a, from_a, changed_a);
  const auto moving_b = take(es, b, from_b, changed_b);
  put(registry, a, from_b, moving_b, *to_a, changed_a);
  put(registry, b, from_a, moving_a, *to_b, changed_b);
  for (auto& [who, changed, other] : {std::tie(a, changed_a, b), std::tie(b, changed_b, a)}) {
    std::ranges::sort(changed);
    changed.erase(std::unique(changed.begin(), changed.end()), changed.end());
    const auto& inventory = registry.get<Component::Inventory>(who);
    auto told = SrvSetMoneyAndItem::create(inventory.zuly);
    for (const auto slot : changed) {
      SrvSetMoneyAndItem::IndexAndItem item{};
      item.set_index(static_cast<uint8_t>(slot));
      item.set_item(es.item_to_item<SrvSetMoneyAndItem>(inventory.items[slot]));
      told.add_items(item);
    }
    registry.ctx<Outbox>().send(Outbox::To::Entity, who, std::move(told));
    tell(registry, who, SrvTrade::DONE, other);
    // Saved at once, both: a crash before one of them is saved would
    // otherwise copy what changed hands.
    es.save_character(who);
  }
}

}  // namespace Trade
