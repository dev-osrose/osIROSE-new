#include "gtest/gtest.h"

#include "components/faction.h"
#include "components/npc.h"
#include "items/store.h"
#include "kit/item_kit.h"
#include "srv_set_money_and_item.h"
#include "srv_store_trade_reply.h"

// PAKCS_STORE_TRADE_REQ: selling to and buying from a townsperson.

using namespace ItemKit;
using RoseCommon::ItemType;
using namespace RoseCommon::Packet;
using Result = SrvStoreTradeReply::StoreTradeResult;

namespace {
constexpr float x0 = 520000, y_0 = 520000;
constexpr uint16_t chief = 1005;  // a townsperson with a store
constexpr uint16_t tab = 217;     // its first tab's store row
constexpr size_t consumables = 42, equipment = 12, materials = 72;

RoseCommon::ItemDef priced(ItemType type, uint16_t subtype, uint16_t id, uint32_t base, uint32_t rate,
                           uint16_t quality = 0) {
  auto item = def(type, subtype, id);
  item.buy_price = base;
  item.sell_price = rate;
  item.quality = quality;
  item.is_stackable = type >= ItemType::ITEM_CONSUMABLE && type <= ItemType::ITEM_ETC2;
  item.durability = 40;
  return item;
}

const auto potion = priced(ItemType::ITEM_CONSUMABLE, 311, 1, 240, 1, 30);  // 240 to buy, 133 to sell
const auto sword = priced(ItemType::ITEM_WEAPON_R, 211, 1, 1200, 0, 30);     // 960 to buy
// What a union's store asks in its union's points (ITEM_TRADE_UNIONPOINT).
constexpr uint16_t potion_points = 7, sword_points = 25;
auto junk() {
  auto item = priced(ItemType::ITEM_ETC, 0, 5, 100, 1);
  item.usage = 0x01;  // ITEM_DONT_SELL
  return item;
}

std::shared_ptr<GameData> data() {
  auto data = std::make_shared<GameData>();
  for (auto item : {potion, sword, junk()}) {
    item.crafting_difficulty = item.id == sword.id && item.type == sword.type ? sword_points : potion_points;
    data->items[{static_cast<uint8_t>(item.type), item.id}] = item;
  }
  data->npc_stores[chief] = {{tab, 0, 0, 0}, 0};
  data->npc_stores[1006] = {{tab, 0, 0, 0}, 3};  // a union's store
  auto& row = data->stores[tab];
  row.assign(50, 0);
  row[2] = 10001;  // column 0: the potion
  row[3] = 8001;   // column 1: the sword
  return data;
}

struct Shop {
  std::unique_ptr<EntitySystem> es = TestKit::entity_system(data());
  Registry& registry = es->registry();
  Entity me = TestKit::character(*es, 501, x0, y_0);
  Entity npc = townsperson(600, chief, x0 + 500);

  Shop() { registry.get<Component::Inventory>(me).zuly = 10000; }

  Entity townsperson(uint16_t id, uint16_t npc_id, float x) {
    const auto entity = registry.create();
    Component::BasicInfo info{};
    info.id = id;
    registry.emplace<Component::BasicInfo>(entity, info);
    registry.emplace<Component::Npc>(entity, Component::Npc{npc_id, 0, 0.f, 0});
    registry.emplace<Component::Position>(entity, x, y_0, uint16_t{0}, uint16_t{1}, uint16_t{1});
    return entity;
  }

  CliStoreTradeReq trade(uint16_t with = 600, uint32_t economy = 1) { return CliStoreTradeReq::create(with, economy); }
  static CliStoreTradeReq::BuyItem buy(uint8_t col, uint16_t amount) {
    CliStoreTradeReq::BuyItem item;
    item.set_tab_id(0);
    item.set_col_id(col);
    item.set_amount(amount);
    return item;
  }
  static CliStoreTradeReq::SellItem sell(uint8_t slot, uint16_t amount) {
    CliStoreTradeReq::SellItem item;
    item.set_inventory_idx(slot);
    item.set_amount(amount);
    return item;
  }
  void send(const CliStoreTradeReq& request) { Items::store_trade(*es, me, request); }
  int64_t zuly() { return registry.get<Component::Inventory>(me).zuly; }
  uint32_t count(size_t slot) {
    const auto item = at(registry, me, slot);
    return item == entt::null ? 0 : registry.get<Component::Item>(item).count;
  }

  template <typename Packet>
  std::vector<const Packet*> got() {
    std::vector<const Packet*> found;
    for (const auto& m : registry.ctx<Outbox>().messages) {
      if (const auto* p = dynamic_cast<const Packet*>(m.packet.get())) {
        EXPECT_EQ(Outbox::To::Entity, m.to);
        found.push_back(p);
      }
    }
    return found;
  }
  std::vector<uint8_t> changed() {
    std::vector<uint8_t> slots;
    for (const auto* p : got<SrvSetMoneyAndItem>()) {
      for (const auto& i : p->get_items()) slots.push_back(i.get_index());
    }
    return slots;
  }
  std::optional<Result> refusal() {
    const auto replies = got<SrvStoreTradeReply>();
    if (replies.empty()) return std::nullopt;
    return replies[0]->get_result();
  }
};
}  // namespace

TEST(Store, BuysWhatItsTabsSell) {
  Shop s;
  auto request = s.trade();
  request.add_buys(Shop::buy(0, 5)).add_buys(Shop::buy(1, 1));
  s.send(request);
  EXPECT_EQ(10000 - 5 * 240 - 960, s.zuly());
  EXPECT_EQ(5u, s.count(consumables));
  const auto bought = at(s.registry, s.me, equipment);
  ASSERT_FALSE(bought == entt::null);
  EXPECT_EQ(1000, s.registry.get<Component::Item>(bought).life);
  EXPECT_EQ(40, s.registry.get<Component::Item>(bought).durability);
  EXPECT_FALSE(s.refusal());
  const auto told = s.got<SrvSetMoneyAndItem>();
  ASSERT_EQ(1u, told.size());
  EXPECT_EQ(s.zuly(), told[0]->get_zuly());
  EXPECT_EQ((std::vector<uint8_t>{equipment, consumables}), s.changed());
}

TEST(Store, SellsWhatTheStoreTakes) {
  Shop s;
  const auto potions = put(s.registry, s.me, consumables, potion);
  s.registry.get<Component::Item>(potions).count = 10;
  auto worn_sword = put(s.registry, s.me, equipment + 1, sword);
  s.registry.get<Component::Item>(worn_sword).durability = 50;
  put(s.registry, s.me, materials, junk());
  put(s.registry, s.me, 7, sword);  // worn: not from the bag
  auto request = s.trade();
  request.add_sells(Shop::sell(consumables, 4))
      .add_sells(Shop::sell(equipment + 1, 1))
      .add_sells(Shop::sell(materials, 1))
      .add_sells(Shop::sell(7, 1));
  s.send(request);
  EXPECT_EQ(10000 + 4 * 133 + 428, s.zuly());
  EXPECT_EQ(6u, s.count(consumables));
  EXPECT_TRUE(at(s.registry, s.me, equipment + 1) == entt::null);
  EXPECT_EQ(1u, s.count(materials));
  EXPECT_FALSE(at(s.registry, s.me, 7) == entt::null);
  EXPECT_EQ((std::vector<uint8_t>{equipment + 1, consumables}), s.changed());
}

TEST(Store, SellsFirstThenBuysUntilTheMoneyRunsOut) {
  Shop s;
  s.registry.get<Component::Inventory>(s.me).zuly = 0;
  const auto potions = put(s.registry, s.me, consumables, potion);
  s.registry.get<Component::Item>(potions).count = 2;
  auto request = s.trade();
  // 266 from the sale buys one potion, not the sword after it.
  request.add_buys(Shop::buy(0, 1)).add_buys(Shop::buy(1, 1)).add_sells(Shop::sell(consumables, 2));
  s.send(request);
  EXPECT_EQ(266 - 240, s.zuly());
  EXPECT_EQ(1u, s.count(consumables));
  EXPECT_TRUE(at(s.registry, s.me, equipment) == entt::null);
  EXPECT_EQ(Result::NO_MONEY, s.refusal());
  EXPECT_EQ(1u, s.got<SrvSetMoneyAndItem>().size());
}

TEST(Store, NoRoomNoSale) {
  Shop s;
  for (size_t slot = consumables; slot < consumables + 30; ++slot) put(s.registry, s.me, slot, def(ItemType::ITEM_CONSUMABLE, 311, 9));
  auto request = s.trade();
  request.add_buys(Shop::buy(0, 1));
  s.send(request);
  EXPECT_EQ(10000, s.zuly());
}

TEST(Store, RefusedAsAWhole) {
  Shop s;
  auto stale = s.trade(600, 7);
  stale.add_buys(Shop::buy(0, 1));
  s.send(stale);
  EXPECT_EQ(Result::PRICE_DIFF, s.refusal());

  Shop nobody;
  nobody.send(nobody.trade(999));
  EXPECT_EQ(Result::INVALID_NPC, nobody.refusal());

  Shop not_a_store;
  not_a_store.townsperson(601, 1200, x0);
  not_a_store.send(not_a_store.trade(601));
  EXPECT_EQ(Result::INVALID_NPC, not_a_store.refusal());

  Shop union_store;  // union 3's, and this player is in none
  union_store.townsperson(602, 1006, x0);
  union_store.send(union_store.trade(602));
  EXPECT_EQ(Result::INVALID_UNION, union_store.refusal());

  Shop other_union;
  other_union.registry.get<Component::Faction>(other_union.me).id = 2;
  other_union.townsperson(602, 1006, x0);
  other_union.send(other_union.trade(602));
  EXPECT_EQ(Result::INVALID_UNION, other_union.refusal());

  Shop far;
  far.registry.get<Component::Position>(far.npc).x = x0 + 7000;
  far.es->update_position(far.npc, x0 + 7000, y_0);
  far.send(far.trade());
  EXPECT_EQ(Result::TOO_FAR, far.refusal());
  EXPECT_EQ(10000, far.zuly());
}

TEST(Store, AUnionsStoreSellsForItsPoints) {
  Shop s;
  auto& faction = s.registry.get<Component::Faction>(s.me);
  faction.id = 3;
  faction.points[2] = 40;
  s.townsperson(602, 1006, x0);
  auto request = s.trade(602);
  request.add_buys(Shop::buy(0, 3));  // 21 points
  request.add_buys(Shop::buy(1, 1));  // 25 more: too many
  s.send(request);
  EXPECT_EQ(19, faction.points[2]);
  EXPECT_EQ(10000, s.zuly());
  EXPECT_EQ(3u, s.count(consumables));
  EXPECT_EQ(Result::NO_POINTS, s.refusal());
}

TEST(Store, MoreThanTheDealWindowHoldsIsDropped) {
  Shop s;
  auto request = s.trade();
  for (int i = 0; i < 11; ++i) request.add_buys(Shop::buy(0, 1));
  s.send(request);
  EXPECT_TRUE(s.registry.ctx<Outbox>().messages.empty());
  EXPECT_EQ(10000, s.zuly());
}
