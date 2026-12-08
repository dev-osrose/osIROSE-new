#include "gtest/gtest.h"

#include "cli_attack.h"
#include "cli_set_weight_req.h"
#include "combat/battle_stats.h"
#include "combat/combat.h"
#include "combat/speed.h"
#include "combat/weight.h"
#include "components/target.h"
#include "dataconsts.h"
#include "kit/test_kit.h"
#include "pk.h"
#include "srv_set_weight.h"

// How much a player may carry (CUserDATA::Cal_MaxWEIGHT) and what too much
// does: from 100 % it walks, from 110 % it cannot attack.

using namespace RoseCommon;

namespace {
constexpr size_t a_bag_slot = 40;

ItemDef def(ItemType type, uint16_t id, uint16_t weight) {
  ItemDef item;
  item.type = type;
  item.id = id;
  item.weight = weight;
  item.is_stackable = type == ItemType::ITEM_ETC;
  return item;
}

// Level 10, STR 20.
Entity carrier(EntitySystem& es) {
  const auto me = TestKit::character(es, 1);
  es.registry().get<Component::Stats>(me).str = 20;
  return me;
}

Entity put(Registry& registry, Entity who, size_t slot, const ItemDef& item, uint32_t count = 1) {
  const auto entity = registry.create();
  Component::Item held{};
  held.life = 1000;
  held.count = count;
  registry.emplace<Component::Item>(entity, held);
  registry.emplace<ItemDef>(entity, item);
  registry.get<Component::Inventory>(who).items[slot] = entity;
  return entity;
}

template <typename Packet>
std::vector<const Packet*> sent(EntitySystem& es) {
  std::vector<const Packet*> found;
  for (const auto& m : es.registry().ctx<Outbox>().messages) {
    if (const auto* p = dynamic_cast<const Packet*>(m.packet.get())) found.push_back(p);
  }
  return found;
}
}  // namespace

TEST(Weight, TheLimitGrowsWithLevelAndStrength) {
  auto es = TestKit::entity_system();
  // 1100 + 10 * 5 + 20 * 6.
  EXPECT_EQ(1270, Battle::max_weight(es->registry(), carrier(*es)));
}

TEST(Weight, GearRaisesTheLimit) {
  auto es = TestKit::entity_system();
  auto& registry = es->registry();
  const auto me = carrier(*es);
  auto belt = def(ItemType::ITEM_ARMOR, 3, 0);
  belt.bonuses = {{Battle::At::WEIGHT, 30}, {Battle::At::STR, 5}};
  put(registry, me, EquippedPosition::ARMOR, belt);
  // 1270 + 30 + 5 * 6.
  EXPECT_EQ(1330, Battle::max_weight(registry, me));
}

TEST(Weight, TheRateIsWhatIsCarriedOfTheLimitUpTo250) {
  auto es = TestKit::entity_system();
  auto& registry = es->registry();
  const auto me = carrier(*es);
  const auto stack = put(registry, me, a_bag_slot, def(ItemType::ITEM_ETC, 2, 100), 7);
  // 700 * 100 / 1270.
  EXPECT_EQ(55, Battle::weight_rate(registry, me));
  registry.get<Component::Item>(stack).count = 99;
  EXPECT_EQ(250, Battle::weight_rate(registry, me));
}

TEST(Weight, WornGearWeighsAndOnlyStacksCountTheirNumber) {
  auto es = TestKit::entity_system();
  auto& registry = es->registry();
  const auto me = carrier(*es);
  put(registry, me, EquippedPosition::ARMOR, def(ItemType::ITEM_ARMOR, 4, 127));
  put(registry, me, a_bag_slot, def(ItemType::ITEM_ARMOR, 4, 127), 5);
  EXPECT_EQ(254u, Battle::weight(registry, me));
  EXPECT_EQ(20, Battle::weight_rate(registry, me));
}

TEST(Weight, FromAHundredPercentARunnerWalks) {
  auto es = TestKit::entity_system();
  auto& registry = es->registry();
  const auto me = carrier(*es);
  const auto stack = put(registry, me, a_bag_slot, def(ItemType::ITEM_ETC, 2, 100), 12);
  Battle::walk_if_loaded(registry, me);
  EXPECT_EQ(MoveMode::RUN, registry.get<Component::ComputedValues>(me).moveMode);
  registry.get<Component::Item>(stack).count = 13;  // 1300 of 1270
  Battle::walk_if_loaded(registry, me);
  EXPECT_EQ(MoveMode::WALK, registry.get<Component::ComputedValues>(me).moveMode);
  EXPECT_EQ(WALK_SPEED, Battle::move_speed(registry, me));
}

TEST(Weight, ALoadedCartGoesNoFasterThan300) {
  auto es = TestKit::entity_system();
  auto& registry = es->registry();
  const auto me = carrier(*es);
  registry.get<Component::ComputedValues>(me).moveMode = MoveMode::DRIVE;
  auto legs = def(ItemType::ITEM_RIDING, 501, 0);
  legs.move_speed = 60;
  auto engine = def(ItemType::ITEM_RIDING, 502, 0);
  engine.move_speed = 90;
  put(registry, me, RidingItem::LEGS, legs);
  put(registry, me, RidingItem::ENGINE, engine);
  EXPECT_EQ(540, Battle::move_speed(registry, me));
  put(registry, me, a_bag_slot, def(ItemType::ITEM_ETC, 2, 100), 13);
  EXPECT_EQ(300, Battle::move_speed(registry, me));
}

TEST(Weight, FromAHundredAndTenPercentAnAttackIsRefused) {
  auto es = TestKit::entity_system();
  auto& registry = es->registry();
  const auto me = carrier(*es);
  const auto them = TestKit::character(*es, 2, 520100);
  registry.set<Pk::Flag>(uint16_t{1}, true);  // fair game: PK on, a rival team
  registry.get<Component::BasicInfo>(them).teamId = 102;
  const auto stack = put(registry, me, a_bag_slot, def(ItemType::ITEM_ETC, 2, 100), 13);
  Combat::attack(*es, me, Packet::CliAttack::create(2));
  EXPECT_TRUE(registry.all_of<Component::Target>(me));  // 102 %: still fights
  registry.remove<Component::Target>(me);
  registry.get<Component::Item>(stack).count = 14;  // 110 %
  Combat::attack(*es, me, Packet::CliAttack::create(2));
  EXPECT_FALSE(registry.all_of<Component::Target>(me));
}

TEST(Weight, AWeightRequestTellsThoseInViewTheServersRate) {
  auto es = TestKit::entity_system();
  auto& registry = es->registry();
  const auto me = carrier(*es);
  put(registry, me, a_bag_slot, def(ItemType::ITEM_ETC, 2, 100), 13);
  // The client's own number is not taken.
  Battle::weight_request(*es, me, Packet::CliSetWeightReq::create(uint8_t{0}));
  const auto told = sent<Packet::SrvSetWeight>(*es);
  ASSERT_EQ(1u, told.size());
  EXPECT_EQ(1, told[0]->get_char_id());
  EXPECT_EQ(102, told[0]->get_weight());
  EXPECT_EQ(102, registry.get<Component::ComputedValues>(me).weightRate);
  EXPECT_EQ(MoveMode::WALK, registry.get<Component::ComputedValues>(me).moveMode);
}
