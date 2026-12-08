#include "gtest/gtest.h"

#include "cli_equip_item.h"
#include "combat/battle_stats.h"
#include "items/inventory.h"
#include "kit/item_kit.h"
#include "srv_equip_item.h"
#include "srv_set_item.h"
#include "srv_speed_changed.h"

// PAKCS_EQUIP_ITEM: wearing from the equipment page, taking off into the bag,
// the two hands, and what is shown.

using namespace ItemKit;
using RoseCommon::ItemType;
using namespace RoseCommon::Packet;

namespace {
constexpr size_t bag = 12;

struct Dresser {
  std::unique_ptr<EntitySystem> es = TestKit::entity_system();
  Registry& registry = es->registry();
  Entity me = TestKit::character(*es, 1);

  void equip(size_t worn, size_t from) { Items::equip_item_packet(*es, me, CliEquipItem::create(worn, from)); }
  std::vector<Outbox::Message>& sent() { return registry.ctx<Outbox>().messages; }

  template <typename Packet>
  std::vector<std::pair<Outbox::To, const Packet*>> packets() {
    std::vector<std::pair<Outbox::To, const Packet*>> found;
    for (const auto& m : sent()) {
      if (const auto* p = dynamic_cast<const Packet*>(m.packet.get())) found.emplace_back(m.to, p);
    }
    return found;
  }

  // The slots a SrvSetItem changed.
  std::vector<uint16_t> changed() {
    std::vector<uint16_t> slots;
    for (const auto& [to, p] : packets<SrvSetItem>()) {
      EXPECT_EQ(Outbox::To::Entity, to);
      for (const auto& i : p->get_items()) slots.push_back(i.get_index());
    }
    return slots;
  }
};

const auto sword = def(ItemType::ITEM_WEAPON_R, 211, 1);
const auto spear = def(ItemType::ITEM_WEAPON_R, 222, 2);
const auto shield = def(ItemType::ITEM_WEAPON_L, 261, 3);
const auto armour = def(ItemType::ITEM_ARMOR, 131, 4);
}  // namespace

TEST(Equip, WornFromTheEquipmentPageAndShownAround) {
  Dresser d;
  const auto item = put(d.registry, d.me, bag + 3, armour);
  d.equip(3, bag + 3);
  EXPECT_EQ(item, at(d.registry, d.me, 3));
  EXPECT_TRUE(at(d.registry, d.me, bag + 3) == entt::null);
  EXPECT_EQ((std::vector<uint16_t>{3, bag + 3}), d.changed());
  const auto shown = d.packets<SrvEquipItem>();
  ASSERT_EQ(1u, shown.size());
  EXPECT_EQ(Outbox::To::Nearby, shown[0].first);
  EXPECT_EQ(3, shown[0].second->get_slot());
  EXPECT_EQ(1u, d.packets<SrvSpeedChanged>().size());
}

TEST(Equip, SwappedWithWhatWasWorn) {
  Dresser d;
  const auto old = put(d.registry, d.me, 7, sword);
  const auto other = put(d.registry, d.me, bag, def(ItemType::ITEM_WEAPON_R, 211, 9));
  d.equip(7, bag);
  EXPECT_EQ(other, at(d.registry, d.me, 7));
  EXPECT_EQ(old, at(d.registry, d.me, bag));
}

TEST(Equip, OnlyInItsOwnSlotFromTheEquipmentPage) {
  Dresser d;
  put(d.registry, d.me, bag, armour);
  d.equip(2, bag);  // armour on the head
  const auto potion = put(d.registry, d.me, 42, def(ItemType::ITEM_CONSUMABLE, 311, 1));
  d.equip(3, 42);  // from the consumables page
  d.equip(12, bag);  // not a worn slot
  EXPECT_TRUE(at(d.registry, d.me, 2) == entt::null);
  EXPECT_TRUE(at(d.registry, d.me, 3) == entt::null);
  EXPECT_EQ(potion, at(d.registry, d.me, 42));
  EXPECT_TRUE(d.sent().empty());  // refused: nothing said, as the original
}

TEST(Equip, NotWhatItCannotWear) {
  Dresser d;
  auto heavy = armour;
  heavy.requirements = {{Battle::At::LEVEL, 50}};
  put(d.registry, d.me, bag, heavy);
  put(d.registry, d.me, bag + 1, armour, 0);  // worn out
  d.equip(3, bag);
  d.equip(3, bag + 1);
  EXPECT_TRUE(at(d.registry, d.me, 3) == entt::null);
}

TEST(Equip, ATwoHandedWeaponPutsTheLeftHandAway) {
  Dresser d;
  const auto held = put(d.registry, d.me, 8, shield);
  const auto two = put(d.registry, d.me, bag, spear);
  d.equip(7, bag);
  EXPECT_EQ(two, at(d.registry, d.me, 7));
  EXPECT_TRUE(at(d.registry, d.me, 8) == entt::null);
  EXPECT_EQ(held, at(d.registry, d.me, bag + 1));  // the first free one
  EXPECT_EQ((std::vector<uint16_t>{7, bag, 8, bag + 1}), d.changed());
  ASSERT_EQ(2u, d.packets<SrvEquipItem>().size());  // both hands shown
}

TEST(Equip, NothingInTheLeftHandWithATwoHandedWeapon) {
  Dresser d;
  put(d.registry, d.me, 7, spear);
  const auto item = put(d.registry, d.me, bag, shield);
  d.equip(8, bag);
  EXPECT_EQ(item, at(d.registry, d.me, bag));
  EXPECT_TRUE(at(d.registry, d.me, 8) == entt::null);
}

TEST(Equip, NoRoomForTheLeftHandNoChange) {
  Dresser d;
  put(d.registry, d.me, 8, shield);
  for (size_t slot = bag; slot <= 41; ++slot) put(d.registry, d.me, slot, armour);
  const auto two = put(d.registry, d.me, bag, spear);
  d.equip(7, bag);
  EXPECT_EQ(two, at(d.registry, d.me, bag));
  EXPECT_TRUE(at(d.registry, d.me, 7) == entt::null);
}

TEST(Equip, TakenOffIntoTheBagOrItStaysOn) {
  Dresser d;
  const auto worn = put(d.registry, d.me, 3, armour);
  d.equip(3, 0);
  EXPECT_TRUE(at(d.registry, d.me, 3) == entt::null);
  EXPECT_EQ(worn, at(d.registry, d.me, bag));
  EXPECT_EQ(Outbox::To::Nearby, d.packets<SrvEquipItem>().at(0).first);

  Dresser full;
  const auto on = put(full.registry, full.me, 3, armour);
  for (size_t slot = bag; slot <= 41; ++slot) put(full.registry, full.me, slot, armour);
  full.equip(3, 0);
  EXPECT_EQ(on, at(full.registry, full.me, 3));
}
