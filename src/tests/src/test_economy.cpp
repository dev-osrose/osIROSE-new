#include "gtest/gtest.h"

#include "items/economy.h"

// CEconomy's prices at the fixed rates.

using RoseCommon::ItemType;

namespace {
RoseCommon::ItemDef item(ItemType type, uint16_t subtype, uint32_t base, uint32_t rate, uint16_t quality = 0) {
  RoseCommon::ItemDef def;
  def.type = type;
  def.subtype = subtype;
  def.buy_price = base;
  def.sell_price = rate;
  def.quality = quality;
  return def;
}

const auto potion = item(ItemType::ITEM_CONSUMABLE, 311, 240, 1, 30);
const auto scroll = item(ItemType::ITEM_CONSUMABLE, 313, 1000, 2);
const auto sword = item(ItemType::ITEM_WEAPON_R, 211, 1200, 0, 30);

Component::Item held(uint8_t durability = 0, uint16_t life = 0, uint16_t gem = 0, bool appraised = false) {
  Component::Item made{};
  made.count = 1;
  made.durability = durability;
  made.life = life;
  made.gemOpt = gem;
  made.isAppraised = appraised;
  return made;
}
}  // namespace

TEST(Economy, BuyingFollowsTheKindOfItem) {
  EXPECT_EQ(240, Items::buy_price(potion));   // essential goods at item rate 50: the base price
  EXPECT_EQ(1100, Items::buy_price(scroll));  // others at town rate 100: 1000 * (1 + 50 * 2 / 1000)
  EXPECT_EQ(960, Items::buy_price(sword));    // equipment by quality: 1200 * 80 / 100
}

TEST(Economy, SellingPaysByCondition) {
  GameData data;
  auto gem = item(ItemType::ITEM_ETC_GEM, 0, 5000, 0);
  gem.id = 3;
  data.items[{static_cast<uint8_t>(gem.type), gem.id}] = gem;
  EXPECT_EQ(133, Items::sell_price(held(), potion, data));  // 240 * 1000 * 100 / 180000
  // 1200 * 40 * 250 * 100 / 1e6 * 5000 / 14000
  EXPECT_EQ(428, Items::sell_price(held(50, 1000), sword, data));
  // Appraised with a gem option: a fifth of the gem's price on top.
  EXPECT_EQ(1428, Items::sell_price(held(50, 1000, 3, true), sword, data));
}

TEST(Economy, TheClientIsToldTheRates) {
  const auto vars = Items::global_vars(1);
  EXPECT_EQ(100, vars.get_world_product());
  EXPECT_EQ(1, vars.get_update_time());
  EXPECT_EQ(100, vars.get_world_rate());
  EXPECT_EQ(100, vars.get_town_rate());
  for (const auto rate : vars.get_item_rate()) EXPECT_EQ(50, rate);  // every one, not only the first
  EXPECT_EQ(1u, vars.get_flags());
}
