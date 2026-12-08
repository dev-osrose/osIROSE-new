#pragma once

#include "gtest/gtest.h"

#include "components/basic_info.h"
#include "components/inventory.h"
#include "components/item.h"
#include "components/position.h"
#include "components/shop.h"
#include "entity_system.h"
#include "items/shops.h"
#include "kit/item_kit.h"
#include "kit/test_kit.h"
#include "outbox.h"

// Personal shops: Ann (object 10) keeps the shop, Bob (11) is 5 m away.
namespace ShopsKit {
using namespace RoseCommon::Packet;
constexpr size_t bag = 12;     // the first bag slot
constexpr size_t uses = 42;    // the first slot of the consumables page

inline RoseCommon::ItemDef sword() { return ItemKit::def(RoseCommon::ItemType::ITEM_WEAPON_R, 1, 1); }
inline RoseCommon::ItemDef arrows() {
  auto def = ItemKit::def(RoseCommon::ItemType::ITEM_CONSUMABLE, 1, 5);
  def.is_stackable = true;
  return def;
}
inline RoseCommon::ItemDef bound() {
  auto def = ItemKit::def(RoseCommon::ItemType::ITEM_WEAPON_R, 1, 2);
  def.usage = 0x02;  // ITEM_DONT_DROP_EXCHANGE
  return def;
}

// An item as a packet names it: kind and count, or for equipment its grade
// and durability.
template <class P>
typename P::Item wire(const RoseCommon::ItemDef& def, uint32_t count = 1, uint8_t refine = 0, uint8_t durability = 0) {
  typename P::Header header{};
  header.set_type(static_cast<uint8_t>(def.type)).set_id(def.id);
  typename P::Data data{};
  if (def.is_stackable) {
    data.set_count(count);
  } else {
    data.set_refine(refine).set_durability(durability).set_life(1000);
  }
  typename P::Item item{};
  item.set_header(header);
  item.set_data(data);
  return item;
}

class ShopsTest : public ::testing::Test {
 protected:
  void SetUp() override {
    es = TestKit::entity_system(TestKit::game_data({sword(), arrows(), bound()}));
    ann = TestKit::character(*es, 10);
    bob = TestKit::character(*es, 11, 520500, 520000);
    blade = ItemKit::put(registry(), ann, bag, sword());
    quiver = ItemKit::put(registry(), ann, uses, arrows());
    registry().get<Component::Item>(quiver).count = 50;
  }
  Registry& registry() { return es->registry(); }
  int64_t& zuly(Entity who) { return registry().get<Component::Inventory>(who).zuly; }

  // Ann opens: the sword at 300 and 20 arrows at 7 each; wants a sword at
  // 200 and 10 arrows at 5 each.
  void open() {
    auto request = CliShopOpen::create();
    CliShopOpen::ShopItem sale{}, stack{}, want{}, many{};
    sale.set_index(bag).set_item(wire<CliShopOpen>(sword())).set_price(300);
    stack.set_index(uses).set_item(wire<CliShopOpen>(arrows(), 20)).set_price(7);
    want.set_index(0).set_item(wire<CliShopOpen>(sword(), 1, 2, 30)).set_price(200);
    many.set_index(1).set_item(wire<CliShopOpen>(arrows(), 10)).set_price(5);
    request.set_sell_count(2).set_wishlist_count(2).set_sell_items({sale, stack}).set_wish_items({want, many});
    request.set_title("Bargains");
    Shops::open(*es, ann, request);
  }
  void look(Entity who = entt::null) { Shops::list(*es, who == entt::null ? bob : who, CliShopListReq::create(10)); }

  template <class Packet>
  std::vector<const Packet*> told(Entity to, Outbox::To how = Outbox::To::Entity) const {
    std::vector<const Packet*> found;
    for (const auto& m : es->registry().ctx<Outbox>().messages) {
      const auto* p = dynamic_cast<const Packet*>(m.packet.get());
      if (p && m.to == how && m.entity == to) found.push_back(p);
    }
    return found;
  }
  void forget() { registry().ctx<Outbox>().messages.clear(); }

  std::unique_ptr<EntitySystem> es;
  Entity ann = entt::null, bob = entt::null, blade = entt::null, quiver = entt::null;
};
}  // namespace ShopsKit
