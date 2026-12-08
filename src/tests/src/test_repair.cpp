#include "gtest/gtest.h"

#include "components/computed_values.h"
#include "components/npc.h"
#include "items/repair.h"
#include "kit/item_kit.h"
#include "srv_appraisal_reply.h"
#include "srv_repaired_from_npc.h"
#include "srv_set_item_life.h"
#include "srv_used_item_to_repair.h"

#include <deque>

// Wear (Dec_WeaponLife, Save_Damage), repairs at an NPC and with a tool,
// and appraisal.

using namespace ItemKit;
using namespace RoseCommon::Packet;
using RoseCommon::ItemType;

namespace {
constexpr float x0 = 520000, y_0 = 520000;
constexpr size_t armor = 3, boots = 6, right_hand = 7, left_hand = 8, bag = 12, consumables = 42;

// Dice that give the numbers they are told (1 to n), then 1.
Battle::Roll dice(std::deque<int32_t> values) {
  auto left = std::make_shared<std::deque<int32_t>>(std::move(values));
  return [left](int32_t n) {
    if (left->empty()) return 1;
    const auto value = left->front();
    left->pop_front();
    return std::min(value, n);
  };
}

RoseCommon::ItemDef priced(ItemType type, uint16_t subtype, uint16_t id, uint32_t base) {
  auto item = def(type, subtype, id);
  item.buy_price = base;
  return item;
}
const auto sword = priced(ItemType::ITEM_WEAPON_R, 211, 1, 1000);
const auto shield = priced(ItemType::ITEM_WEAPON_L, 261, 2, 1000);
const auto mail = priced(ItemType::ITEM_ARMOR, 0, 3, 1000);
const auto shoes = priced(ItemType::ITEM_BOOTS, 0, 4, 1000);
auto tool(uint16_t id, int32_t value) {
  auto item = priced(ItemType::ITEM_CONSUMABLE, 315, id, 50);
  item.add_stat_value = value;
  item.is_stackable = true;
  return item;
}

struct Gear {
  std::unique_ptr<EntitySystem> es = TestKit::entity_system(std::make_shared<GameData>());
  Registry& registry = es->registry();
  Entity me = TestKit::character(*es, 501, x0, y_0);

  Component::Item& item(size_t slot) { return registry.get<Component::Item>(at(registry, me, slot)); }
  Entity put_worn(size_t slot, const RoseCommon::ItemDef& def, uint16_t life = full_life, uint8_t durability = 40) {
    const auto entity = put(registry, me, slot, def, life);
    registry.get<Component::Item>(entity).durability = durability;
    return entity;
  }
  Entity townsperson(uint16_t id, float x) {
    const auto entity = registry.create();
    Component::BasicInfo info{};
    info.id = id;
    registry.emplace<Component::BasicInfo>(entity, info);
    registry.emplace<Component::Npc>(entity, Component::Npc{1005, 0, 0.f, 0});
    registry.emplace<Component::Position>(entity, x, y_0, uint16_t{0}, uint16_t{1}, uint16_t{1});
    return entity;
  }
  int64_t& zuly() { return registry.get<Component::Inventory>(me).zuly; }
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
};
}  // namespace

TEST(Repair, FeesFollowTheOriginal) {
  EXPECT_EQ(150, Items::npc_repair_fee(1000, 40, 500));  // (1000 + 1000) / 400000 * 50 * 600
  EXPECT_EQ(25, Items::npc_repair_fee(1000, 40, 1000));  // a whole item still costs a little
  EXPECT_EQ(105, Items::appraisal_fee(5000, 20));        // (5000 + 10000) * 70 / 10000
}

TEST(Repair, APlainToolCostsDurabilityByHowWornTheItemIs) {
  EXPECT_EQ(2, Items::tool_durability_cost(400, 20, 49));  // (1400 - 400) * 60 / 60 / 400 = 2.5
  EXPECT_EQ(0, Items::tool_durability_cost(1000, 20, 0));
}

TEST(Repair, AHitWearsAPieceByTheRoll) {
  std::vector<size_t> plain, shielded;
  for (const uint32_t roll : {100, 65, 47, 32, 16, 8, 7}) plain.push_back(Items::hit_slot(roll, false));
  for (const uint32_t roll : {61, 31, 23, 17, 10, 6, 5}) shielded.push_back(Items::hit_slot(roll, true));
  EXPECT_EQ((std::vector<size_t>{3, 3, 6, 5, 4, 2, 1}), plain);
  EXPECT_EQ((std::vector<size_t>{8, 3, 6, 2, 4, 5, 1}), shielded);
}

TEST(Wear, LifeGoesDownAndTheClientHearsEveryTenth) {
  Gear g;
  g.put_worn(right_hand, sword, 11);
  Items::wear(g.registry, g.me, right_hand);
  EXPECT_EQ(10, g.item(right_hand).life);
  ASSERT_EQ(1u, g.got<SrvSetItemLife>().size());
  EXPECT_EQ(right_hand, g.got<SrvSetItemLife>()[0]->get_index());
  EXPECT_EQ(10, g.got<SrvSetItemLife>()[0]->get_life());
  Items::wear(g.registry, g.me, right_hand);
  EXPECT_EQ(1u, g.got<SrvSetItemLife>().size());
  g.item(right_hand).life = 0;
  Items::wear(g.registry, g.me, right_hand);  // worn out: no lower
  EXPECT_EQ(0, g.item(right_hand).life);
}

TEST(Wear, ASwingWearsTheWeaponNowAndThen) {
  Gear g;
  g.put_worn(right_hand, sword, 500, 40);
  Items::wear_weapon(g.registry, g.me, dice({639}));  // below 40 + 600
  EXPECT_EQ(500, g.item(right_hand).life);
  Items::wear_weapon(g.registry, g.me, dice({640}));
  EXPECT_EQ(499, g.item(right_hand).life);
  // On a cart the weapon is not used.
  g.registry.get<Component::ComputedValues>(g.me).moveMode = RoseCommon::MoveMode::DRIVE;
  Items::wear_weapon(g.registry, g.me, dice({710}));
  EXPECT_EQ(499, g.item(right_hand).life);
}

TEST(Wear, AHitWearsAWornPiece) {
  Gear g;
  g.put_worn(armor, mail, 500, 40);
  g.put_worn(boots, shoes, 500, 40);
  // One time in four: 101 or more is no wear.
  Items::wear_armour(g.registry, g.me, 0, dice({101, 120}));
  EXPECT_EQ(500, g.item(armor).life);
  // 65: the armour; 1 + 119 >= 40 + 10 - 0.
  Items::wear_armour(g.registry, g.me, 0, dice({65, 120}));
  EXPECT_EQ(499, g.item(armor).life);
  // 47: the boots, but 1 + 0 < 50 - 100 * 0.1.
  Items::wear_armour(g.registry, g.me, 100, dice({47, 1}));
  EXPECT_EQ(500, g.item(boots).life);
  // A heavy hit makes it likelier: 1 + 0 >= 50 - 500 * 0.1.
  Items::wear_armour(g.registry, g.me, 500, dice({47, 1}));
  EXPECT_EQ(499, g.item(boots).life);
  // With a shield, 61 and up wear the shield.
  g.put_worn(left_hand, shield, 500, 40);
  Items::wear_armour(g.registry, g.me, 0, dice({61, 120}));
  EXPECT_EQ(499, g.item(left_hand).life);
}

TEST(Repair, AnNpcMendsForItsFee) {
  Gear g;
  g.townsperson(600, x0 + 500);
  g.put_worn(armor, mail, 500, 40);
  g.zuly() = 1000;
  Items::repair_at_npc(*g.es, g.me, CliRepairNpc::create(600, armor));
  EXPECT_EQ(1000, g.item(armor).life);
  EXPECT_EQ(850, g.zuly());
  const auto told = g.got<SrvRepairedFromNpc>();
  ASSERT_EQ(1u, told.size());
  EXPECT_EQ(850, told[0]->get_zuly());
  ASSERT_EQ(1u, told[0]->get_items().size());
  EXPECT_EQ(armor, told[0]->get_items()[0].get_index());
  EXPECT_EQ(1000u, told[0]->get_items()[0].get_item().get_data().get_life());
}

TEST(Repair, RefusedAtTheNpc) {
  Gear g;
  g.townsperson(600, x0 + 500);
  g.townsperson(601, x0 + 7000);  // too far
  g.put_worn(armor, mail, 500, 40);
  g.put_worn(boots, shoes, 500, 0);  // durability gone: beyond mending
  put(g.registry, g.me, consumables, tool(9, 0));
  g.zuly() = 1000;
  Items::repair_at_npc(*g.es, g.me, CliRepairNpc::create(601, armor));
  Items::repair_at_npc(*g.es, g.me, CliRepairNpc::create(999, armor));
  Items::repair_at_npc(*g.es, g.me, CliRepairNpc::create(600, boots));
  Items::repair_at_npc(*g.es, g.me, CliRepairNpc::create(600, consumables));
  Items::repair_at_npc(*g.es, g.me, CliRepairNpc::create(600, bag));  // nothing there
  Items::repair_at_npc(*g.es, g.me, CliRepairNpc::create(600, 9999));
  g.zuly() = 149;
  Items::repair_at_npc(*g.es, g.me, CliRepairNpc::create(600, armor));
  EXPECT_TRUE(g.got<SrvRepairedFromNpc>().empty());
  EXPECT_EQ(500, g.item(armor).life);
}

TEST(Repair, AToolMendsAndIsUsedUp) {
  Gear g;
  g.put_worn(bag, sword, 400, 20);
  const auto tools = put(g.registry, g.me, consumables, tool(9, 0));
  g.registry.get<Component::Item>(tools).count = 2;
  Items::repair_with_tool(*g.es, g.me, CliRepairUseItem::create(consumables, bag), dice({50}));
  EXPECT_EQ(1000, g.item(bag).life);
  EXPECT_EQ(18, g.item(bag).durability);  // a plain tool: 2 durability
  EXPECT_EQ(1u, g.item(consumables).count);
  const auto told = g.got<SrvUsedItemToRepair>();
  ASSERT_EQ(1u, told.size());
  ASSERT_EQ(2u, told[0]->get_items().size());
  EXPECT_EQ(consumables, told[0]->get_items()[0].get_index());
  EXPECT_EQ(bag, told[0]->get_items()[1].get_index());

  // A better tool costs nothing; the last one goes.
  g.registry.get<RoseCommon::ItemDef>(tools).add_stat_value = 1;
  g.item(bag).life = 10;
  Items::repair_with_tool(*g.es, g.me, CliRepairUseItem::create(consumables, bag), dice({100}));
  EXPECT_EQ(18, g.item(bag).durability);
  EXPECT_TRUE(at(g.registry, g.me, consumables) == entt::null);
}

TEST(Repair, NotAToolOrNotEquipment) {
  Gear g;
  g.put_worn(bag, sword, 400, 20);
  put(g.registry, g.me, consumables, priced(ItemType::ITEM_CONSUMABLE, 311, 5, 10));  // a potion
  put(g.registry, g.me, consumables + 1, tool(9, 0));
  Items::repair_with_tool(*g.es, g.me, CliRepairUseItem::create(consumables, bag), dice({}));
  Items::repair_with_tool(*g.es, g.me, CliRepairUseItem::create(consumables + 1, consumables), dice({}));
  Items::repair_with_tool(*g.es, g.me, CliRepairUseItem::create(9999, bag), dice({}));
  EXPECT_TRUE(g.got<SrvUsedItemToRepair>().empty());
  EXPECT_EQ(400, g.item(bag).life);
}

TEST(Appraisal, ForItsFee) {
  Gear g;
  g.put_worn(bag, sword, 1000, 20);
  g.item(bag).isAppraised = false;
  g.zuly() = 100;  // the fee is (1000 + 10000) * 70 / 10000 = 77
  Items::appraise(*g.es, g.me, CliAppraisalReq::create(bag));
  EXPECT_TRUE(g.item(bag).isAppraised);
  EXPECT_EQ(23, g.zuly());
  ASSERT_EQ(1u, g.got<SrvAppraisalReply>().size());
  EXPECT_EQ(bag, g.got<SrvAppraisalReply>()[0]->get_result().get_index());
  EXPECT_EQ(0, g.got<SrvAppraisalReply>()[0]->get_result().get_result());
  // Already appraised: nothing.
  Items::appraise(*g.es, g.me, CliAppraisalReq::create(bag));
  EXPECT_EQ(1u, g.got<SrvAppraisalReply>().size());
}

TEST(Appraisal, NotEnoughMoney) {
  Gear g;
  g.put_worn(bag, sword, 1000, 20);
  g.item(bag).isAppraised = false;
  g.zuly() = 76;
  Items::appraise(*g.es, g.me, CliAppraisalReq::create(bag));
  EXPECT_FALSE(g.item(bag).isAppraised);
  EXPECT_EQ(76, g.zuly());
  ASSERT_EQ(1u, g.got<SrvAppraisalReply>().size());
  EXPECT_EQ(1, g.got<SrvAppraisalReply>()[0]->get_result().get_result());
}
