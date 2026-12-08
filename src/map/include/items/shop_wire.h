#pragma once

#include "components/item.h"
#include "components/shop.h"
#include "entity_system.h"
#include "itemdb.h"

#include <cstdint>

// Items as the shop packets name them, and as they are shown.
namespace Shops {
// The kind, count and grade an item in a request names. The count means
// something only for what stacks, the grade only for what does not.
struct Named {
  uint8_t type = 0;
  uint16_t id = 0;
  uint32_t count = 0;
  Component::Item stats{};
};

template <class I>
Named named(const I& item) {
  const auto header = item.get_header();
  const auto data = item.get_data();
  Named n;
  n.type = static_cast<uint8_t>(header.get_type());
  n.id = static_cast<uint16_t>(header.get_id());
  n.count = data.get_count();
  n.stats.refine = static_cast<uint8_t>(data.get_refine());
  n.stats.durability = static_cast<uint8_t>(data.get_durability());
  n.stats.life = static_cast<uint16_t>(data.get_life());
  n.stats.hasSocket = data.get_hasSocket() != 0;
  n.stats.isAppraised = data.get_isAppraised() != 0;
  n.stats.gemOpt = static_cast<uint16_t>(data.get_gem_opt());
  return n;
}

// `count` of the item `item` (an entity), for packet P.
template <class P>
typename P::Item shown(const EntitySystem& es, Entity item, uint32_t count) {
  auto wire = es.item_to_item<P>(item);
  if (es.registry().get<RoseCommon::ItemDef>(item).is_stackable) {
    typename P::Data data{};
    data.set_count(count);
    wire.set_data(data);
  }
  return wire;
}

// What a want asks for, for packet P.
template <class P>
typename P::Item shown(const Component::Shop::Want& want) {
  typename P::Header header{};
  header.set_type(want.type).set_id(want.id);
  typename P::Data data{};
  if (want.stacks) {
    data.set_count(want.count);
  } else {
    const auto& w = want.least;
    data.set_refine(w.refine).set_durability(w.durability).set_life(w.life).set_hasSocket(w.hasSocket);
    data.set_isAppraised(w.isAppraised).set_gem_opt(w.gemOpt);
  }
  typename P::Item item{};
  item.set_header(header);
  item.set_data(data);
  return item;
}

// Whether `def` may change hands (not ITEM_DONT_DROP_EXCHANGE, not past the
// riding items).
bool tradeable(const RoseCommon::ItemDef& def);
// The open shop object `id` is, in `customer`'s view and within reach.
Entity owner_near(const EntitySystem&, Entity customer, uint16_t id);
}  // namespace Shops
