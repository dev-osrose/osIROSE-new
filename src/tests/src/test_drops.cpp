#include "gtest/gtest.h"

#include "items/drops.h"

#include <deque>

// CCal::Get_DropITEM.

using Items::Drop;

namespace {
// Dice that give the numbers they are told, each taken modulo the range (a
// roll of n is 1 more), and 0 once they run out.
Battle::Roll told(std::deque<int32_t> values) {
  auto queue = std::make_shared<std::deque<int32_t>>(std::move(values));
  return [queue](int32_t n) {
    int32_t value = 0;
    if (!queue->empty()) {
      value = queue->front();
      queue->pop_front();
    }
    return value % n + 1;
  };
}

Items::MonsterDrops monster(int32_t drop_money, int32_t drop_item) { return {10, 100, drop_money, drop_item}; }

constexpr Items::Killer killer{10, 0, 0};

RoseCommon::ItemDef item(RoseCommon::ItemType type, uint16_t id, uint16_t durability = 0, uint8_t rarity = 0) {
  RoseCommon::ItemDef def;
  def.type = type;
  def.id = id;
  def.durability = durability;
  def.rarity_type = rarity;
  return def;
}

// Row 100 (the monster's) and row 20 (map 20's). Entry n is Values[1 + n].
GameData data(int32_t own, int32_t map) {
  GameData data;
  auto& own_row = data.drops[100];
  own_row.assign(60, 0);
  own_row[1] = own;
  own_row[1 + 36] = 12001;  // what entry 2 picks with a further roll of 0: entry 26 + 2 * 5
  auto& map_row = data.drops[20];
  map_row.assign(60, 0);
  map_row[1] = map;
  using RoseCommon::ItemType;
  for (const auto& def : {item(ItemType::ITEM_CONSUMABLE, 5), item(ItemType::ITEM_ETC, 1),
                          item(ItemType::ITEM_WEAPON_R, 1, 50), item(ItemType::ITEM_WEAPON_R, 2, 50, 3)}) {
    data.items[{static_cast<uint8_t>(def.type), def.id}] = def;
  }
  return data;
}

std::optional<Drop> drop_of(const Items::MonsterDrops& m, const GameData& d, std::deque<int32_t> dice) {
  return Items::roll_drop(killer, m, 20, d, told(std::move(dice)));
}
}  // namespace

TEST(Drops, NothingForAKillerTenLevelsAbove) {
  EXPECT_FALSE(Items::roll_drop({20, 0, 0}, monster(100, 40), 20, data(10005, 0), told({})));
}

TEST(Drops, ABadRollDropsNothing) {
  // 100 + 40 - 100 - 10 - 56 is below zero.
  EXPECT_FALSE(drop_of(monster(100, 40), data(10005, 0), {99}));
}

TEST(Drops, MoneyGrowsWithTheMonsterLevelAndTheRoll) {
  // DROP_VAR = (100 + 40 - 1 - 10 - 16 * 3.5) * 0.38 = 27, and the money roll
  // of 1 is within the 100 percent.
  const auto dropped = drop_of(monster(100, 40), data(10005, 0), {0, 0});
  ASSERT_TRUE(dropped);
  EXPECT_EQ(Items::money_type, dropped->type);
  EXPECT_EQ(72u, dropped->count);  // (10 + 20) * (10 + 27 + 40) * 100 / 3200
}

TEST(Drops, AnItemOfTheMonsterRowOrTheMapRow) {
  // A money roll of 100 is above 0 percent; then 40 - 1 >= 0: its own row.
  const auto own = drop_of(monster(0, 40), data(10005, 12001), {0, 99, 0, 0});
  ASSERT_TRUE(own);
  EXPECT_EQ(10, own->type);
  EXPECT_EQ(5, own->id);
  EXPECT_EQ(1u, own->count);
  // A drop item of 5: chance (100 + 5 - 1 - 10 - 56) * 0.38 = 14, and
  // 5 - 100 < 0 takes the map's row.
  const auto map = drop_of(monster(0, 5), data(10005, 12001), {0, 99, 99, 0, 0});
  ASSERT_TRUE(map);
  EXPECT_EQ(12, map->type);
  EXPECT_EQ(1, map->id);
}

TEST(Drops, OneToFourPicksFromAFurtherSet) {
  const auto dropped = drop_of(monster(0, 40), data(2, 0), {0, 99, 0, 0, 0, 0});
  ASSERT_TRUE(dropped);
  EXPECT_EQ(12, dropped->type);
  EXPECT_EQ(1, dropped->id);
  EXPECT_EQ(1u, dropped->count);  // 1 + ((10 + 10) / 9 + 1) / (27 + 4)
}

TEST(Drops, EquipmentGetsAnOptionDurabilityAndLife) {
  const auto dropped = drop_of(monster(0, 40), data(8001, 0), {0, 99, 0, 0, 0, 0, 0, 0, 0});
  ASSERT_TRUE(dropped);
  EXPECT_EQ(8, dropped->type);
  EXPECT_EQ(1, dropped->id);
  // (10 * 0.4 + 5 * 4 + 80 - 1) * 24 / 14 - 100 > 0: an option of the Taiwan
  // table, 1 to 6 for a roll of 0.
  EXPECT_EQ(1, dropped->gem_opt);
  EXPECT_TRUE(dropped->appraised);
  EXPECT_EQ(50, dropped->durability);  // 50 * (3 + 80 + 320) * 0.5 / 201
  EXPECT_EQ(619, dropped->life);       // (40 + 200) * 80 / 31
}

TEST(Drops, RareEquipmentGetsARareOption) {
  const auto dropped = drop_of(monster(0, 40), data(8002, 0), {0, 99, 0, 0, 7});
  ASSERT_TRUE(dropped);
  EXPECT_EQ(107, dropped->gem_opt);
}

TEST(Drops, NotWhatTheTablesDoNotKnow) {
  EXPECT_FALSE(drop_of(monster(0, 40), data(9999, 0), {0, 99, 0, 0}));
}
