#include "gtest/gtest.h"

#include "combat/battle_stats.h"
#include "components/computed_values.h"
#include "components/stats.h"
#include "items/wearing.h"
#include "kit/item_kit.h"

// What may be worn where (GetEquipPOS, Check_EquipCondition).

using namespace ItemKit;
using RoseCommon::ItemType;

TEST(Wearing, EachKindHasItsSlot) {
  EXPECT_EQ(1u, Items::worn_slot(def(ItemType::ITEM_GOGGLES, 111, 1)));
  EXPECT_EQ(2u, Items::worn_slot(def(ItemType::ITEM_HELMET, 121, 1)));
  EXPECT_EQ(3u, Items::worn_slot(def(ItemType::ITEM_ARMOR, 131, 1)));
  EXPECT_EQ(5u, Items::worn_slot(def(ItemType::ITEM_GAUNTLET, 141, 1)));
  EXPECT_EQ(6u, Items::worn_slot(def(ItemType::ITEM_BOOTS, 151, 1)));
  EXPECT_EQ(4u, Items::worn_slot(def(ItemType::ITEM_BACKPACK, 161, 1)));
  EXPECT_EQ(10u, Items::worn_slot(def(ItemType::ITEM_RING, 171, 1)));
  EXPECT_EQ(9u, Items::worn_slot(def(ItemType::ITEM_RING, 172, 1)));
  EXPECT_EQ(11u, Items::worn_slot(def(ItemType::ITEM_RING, 173, 1)));
  EXPECT_FALSE(Items::worn_slot(def(ItemType::ITEM_RING, 174, 1)));
  EXPECT_EQ(7u, Items::worn_slot(def(ItemType::ITEM_WEAPON_R, 211, 1)));
  EXPECT_EQ(8u, Items::worn_slot(def(ItemType::ITEM_WEAPON_L, 261, 1)));
  EXPECT_FALSE(Items::worn_slot(def(ItemType::ITEM_CONSUMABLE, 311, 1)));
  EXPECT_FALSE(Items::worn_slot(def(ItemType::ITEM_RIDING, 511, 1)));
}

TEST(Wearing, TwoHandedButTheWand) {
  EXPECT_FALSE(Items::two_handed(def(ItemType::ITEM_WEAPON_R, 211, 1)));
  EXPECT_TRUE(Items::two_handed(def(ItemType::ITEM_WEAPON_R, 221, 1)));
  EXPECT_TRUE(Items::two_handed(def(ItemType::ITEM_WEAPON_R, 231, 1)));
  EXPECT_FALSE(Items::two_handed(def(ItemType::ITEM_WEAPON_R, 242, 1)));
  EXPECT_TRUE(Items::two_handed(def(ItemType::ITEM_WEAPON_R, 253, 1)));
  EXPECT_TRUE(Items::two_handed(def(ItemType::ITEM_WEAPON_R, 255, 1)));
  EXPECT_FALSE(Items::two_handed(def(ItemType::ITEM_WEAPON_R, 271, 1)));
  EXPECT_FALSE(Items::two_handed(def(ItemType::ITEM_WEAPON_L, 221, 1)));
}

TEST(Wearing, TheClassTableListsJobs) {
  GameData data;
  data.classes = {{0, {0, 0, 0}}, {41, {0, 111, 121, 0, 999}}};
  EXPECT_TRUE(data.class_includes(0, 222));
  EXPECT_TRUE(data.class_includes(41, 121));
  EXPECT_FALSE(data.class_includes(41, 211));
  EXPECT_FALSE(data.class_includes(41, 999));  // past the 0
  EXPECT_FALSE(data.class_includes(5, 111));   // no such row
}

namespace {
struct Wearer {
  std::shared_ptr<GameData> data = std::make_shared<GameData>();
  Registry registry;
  Entity me = entt::null;

  Wearer() {
    data->classes = {{41, {0, 111, 121, 0}}};
    registry = TestKit::registry(data);
    me = TestKit::player(registry, 1);
    registry.get<Component::BasicInfo>(me).job = 111;
    registry.emplace<Component::Inventory>(me);
    registry.emplace<Component::ComputedValues>(me);
    registry.emplace<Component::Level>(me).level = 20;
    auto& stats = registry.emplace<Component::Stats>(me);
    stats.str = 30;
    stats.dex = 15;
  }

  bool may(const RoseCommon::ItemDef& item, uint16_t life = full_life) {
    Component::Item made{};
    made.life = life;
    return Items::may_wear(registry, me, made, item);
  }
};

RoseCommon::ItemDef needing(std::vector<RoseCommon::ItemBonus> requirements, uint16_t jobs = 0) {
  auto item = def(ItemType::ITEM_ARMOR, 131, 5);
  item.requirements = std::move(requirements);
  item.equipable_jobs = jobs;
  return item;
}
}  // namespace

TEST(Wearing, LevelAndStatsWithWhatTheGearAdds) {
  Wearer w;
  EXPECT_EQ(30, Battle::ability(w.registry, w.me, Battle::At::STR));
  EXPECT_EQ(20, Battle::ability(w.registry, w.me, Battle::At::LEVEL));
  EXPECT_FALSE(Battle::ability(w.registry, w.me, Battle::At::ATTACK));
  auto ring = def(ItemType::ITEM_RING, 171, 2);
  ring.bonuses = {{Battle::At::DEX, 6}};
  put(w.registry, w.me, 10, ring);
  EXPECT_EQ(21, Battle::ability(w.registry, w.me, Battle::At::DEX));

  EXPECT_TRUE(w.may(needing({{Battle::At::LEVEL, 20}, {Battle::At::STR, 30}})));
  EXPECT_FALSE(w.may(needing({{Battle::At::LEVEL, 21}})));
  EXPECT_FALSE(w.may(needing({{Battle::At::STR, 31}})));
  EXPECT_TRUE(w.may(needing({{Battle::At::DEX, 21}})));
  EXPECT_TRUE(w.may(needing({{Battle::At::ATTACK, 999}})));  // not a stat: not checked
}

TEST(Wearing, TheJobAndLifeLeft) {
  Wearer w;
  EXPECT_TRUE(w.may(needing({}, 41)));
  w.registry.get<Component::BasicInfo>(w.me).job = 211;
  EXPECT_FALSE(w.may(needing({}, 41)));
  EXPECT_FALSE(w.may(needing({}, 7)));  // a row the table lacks
  EXPECT_TRUE(w.may(needing({})));
  EXPECT_FALSE(w.may(needing({}), 0));
}
