#include "gtest/gtest.h"

#include "combat/battle_stats.h"
#include "combat/experience.h"
#include "components/life.h"
#include "components/magic.h"
#include "components/stamina.h"
#include "components/states.h"
#include "components/stats.h"
#include "items/consumables.h"
#include "kit/item_kit.h"
#include "skills/effects.h"
#include "srv_clear_status.h"
#include "srv_set_item.h"
#include "srv_use_item.h"

// PAKCS_USE_ITEM: consumables at once or over time, their cooldowns, and
// what is shown.

using namespace ItemKit;
using RoseCommon::ItemType;
using namespace RoseCommon::Packet;
using namespace std::chrono_literals;

namespace {
constexpr size_t slot = 42;  // the first consumables slot
constexpr uint16_t medicine = 311;
constexpr uint16_t hp_state = 62;
constexpr uint16_t better_hp_state = 63;
constexpr uint16_t mp_state = 4;
const auto t0 = Items::Clock::time_point{} + 1h;

RoseCommon::ItemDef consumable(uint16_t id, uint16_t at, int32_t value, uint16_t status = 0) {
  auto item = def(ItemType::ITEM_CONSUMABLE, medicine, id);
  item.add_stat_type = at;
  item.add_stat_value = value;
  item.status_id = status;
  item.cooldown_kind = 1;
  item.cooldown_s = 10;
  return item;
}

std::shared_ptr<GameData> data() {
  auto data = std::make_shared<GameData>();
  // Each potion item's state applies itself, giving so much a second.
  data->statuses[hp_state] = {1, true, {{hp_state, 100}}};
  data->statuses[better_hp_state] = {1, true, {{better_hp_state, 200}}};
  data->statuses[mp_state] = {2, true, {{mp_state, 16}}};
  return data;
}

struct User {
  std::unique_ptr<EntitySystem> es = TestKit::entity_system(data());
  Registry& registry = es->registry();
  Entity me = TestKit::character(*es, 7);

  User() {
    auto& life = registry.get<Component::Life>(me);
    life.hp = 100;
    life.maxHp = 1000;
    auto& magic = registry.get<Component::Magic>(me);
    magic.mp = 10;
    magic.maxMp = 500;
  }

  Entity hold(const RoseCommon::ItemDef& item, uint32_t count = 3, size_t at = slot) {
    const auto entity = put(registry, me, at, item);
    registry.get<Component::Item>(entity).count = count;
    return entity;
  }
  bool use(Items::Clock::time_point now = t0, size_t at = slot) { return Items::use_item(*es, me, at, now); }
  int32_t hp() { return registry.get<Component::Life>(me).hp; }
  int32_t mp() { return registry.get<Component::Magic>(me).mp; }
  std::vector<Outbox::Message>& sent() { return registry.ctx<Outbox>().messages; }

  template <typename Packet>
  std::vector<std::pair<Outbox::To, const Packet*>> packets() {
    std::vector<std::pair<Outbox::To, const Packet*>> found;
    for (const auto& m : sent()) {
      if (const auto* p = dynamic_cast<const Packet*>(m.packet.get())) found.emplace_back(m.to, p);
    }
    return found;
  }
};
}  // namespace

TEST(UseItem, HealsAtOnceAndShowsIt) {
  User u;
  const auto item = u.hold(consumable(11, Battle::At::HP, 500));
  EXPECT_TRUE(u.use());
  EXPECT_EQ(600, u.hp());
  EXPECT_EQ(2u, u.registry.get<Component::Item>(item).count);
  const auto used = u.packets<SrvUseItem>();
  ASSERT_EQ(2u, used.size());
  // Everyone in view: no index; the user: the slot, one fewer.
  EXPECT_EQ(Outbox::To::Nearby, used[0].first);
  EXPECT_EQ(11, used[0].second->get_item_id());
  EXPECT_TRUE(used[0].second->get_slot().empty());
  EXPECT_EQ(Outbox::To::Entity, used[1].first);
  EXPECT_EQ((std::vector<uint8_t>{slot}), used[1].second->get_slot());
}

TEST(UseItem, NoMoreThanTheMostAndStaminaToo) {
  User u;
  u.hold(consumable(11, Battle::At::HP, 5000));
  u.hold(consumable(31, Battle::At::MP, 600), 3, slot + 1);
  u.hold(consumable(41, Battle::At::STAMINA, 9000), 3, slot + 2);
  EXPECT_TRUE(u.use());
  EXPECT_TRUE(u.use(t0 + 20s, slot + 1));  // past the cooldown they share
  EXPECT_TRUE(u.use(t0 + 40s, slot + 2));
  EXPECT_EQ(1000, u.hp());
  EXPECT_EQ(500, u.mp());
  EXPECT_EQ(Battle::max_stamina, u.registry.get<Component::Stamina>(u.me).stamina);
}

TEST(UseItem, TheLastOneEmptiesTheSlot) {
  User u;
  u.hold(consumable(11, Battle::At::HP, 50), 1);
  EXPECT_TRUE(u.use());
  EXPECT_TRUE(at(u.registry, u.me, slot) == entt::null);
  const auto set = u.packets<SrvSetItem>();
  ASSERT_EQ(1u, set.size());
  EXPECT_EQ(Outbox::To::Entity, set[0].first);
  EXPECT_EQ(slot, set[0].second->get_items(0).get_index());
  EXPECT_EQ(1u, u.packets<SrvUseItem>().size());  // only the one shown around
}

TEST(UseItem, NotAgainBeforeItsCooldown) {
  User u;
  u.hold(consumable(11, Battle::At::HP, 50));
  u.hold(consumable(12, Battle::At::HP, 50), 3, slot + 1);  // the same kind of cooldown
  EXPECT_TRUE(u.use());
  EXPECT_FALSE(u.use(t0 + 10s, slot + 1));
  EXPECT_TRUE(u.use(t0 + 10s + 1ms, slot + 1));
}

TEST(UseItem, RefusedSaysNothing) {
  User u;
  auto clever = consumable(11, Battle::At::HP, 50);
  clever.need_stat_type = Battle::At::INT;
  clever.need_stat_value = 99;
  u.hold(clever);
  EXPECT_FALSE(u.use());
  EXPECT_FALSE(u.use(t0, slot + 1));  // empty
  put(u.registry, u.me, 12, def(ItemType::ITEM_ARMOR, 131, 1));
  EXPECT_FALSE(u.use(t0, 12));  // not a consumable
  EXPECT_FALSE(u.use(t0, 3000));
  EXPECT_EQ(100, u.hp());
  EXPECT_TRUE(u.sent().empty());
}

TEST(UseItem, KindsOfLaterRowsAreKept) {
  // Event items and the rest are not done yet; a scroll or book of no
  // skill and fuel without a cart are refused.
  for (const uint16_t kind : {313, 314, 315, 316, 317, 321}) {
    User u;
    auto item = consumable(11, Battle::At::HP, 50);
    item.subtype = kind;
    const auto held = u.hold(item);
    EXPECT_FALSE(u.use()) << kind;
    EXPECT_EQ(3u, u.registry.get<Component::Item>(held).count) << kind;
  }
}

TEST(UseItem, APotionGivesOverTime) {
  User u;
  u.hold(consumable(1, Battle::At::HP, 300, hp_state));
  EXPECT_TRUE(u.use());
  EXPECT_EQ(100, u.hp());  // nothing at once
  Items::brew(u.registry, 1000);
  EXPECT_EQ(200, u.hp());
  EXPECT_TRUE(u.packets<SrvClearStatus>().empty());
  Items::brew(u.registry, 5000);
  EXPECT_EQ(400, u.hp());
  EXPECT_FALSE(u.registry.all_of<Component::Potions>(u.me));
  // It ends as a state does: the HP now, for the client's count.
  const auto cleared = u.packets<SrvClearStatus>();
  ASSERT_EQ(1u, cleared.size());
  EXPECT_EQ(Outbox::To::Nearby, cleared[0].first);
  EXPECT_EQ(0u, cleared[0].second->get_status());
  EXPECT_EQ((std::vector<int16_t>{400}), cleared[0].second->get_values());
}

TEST(UseItem, OnlyTheMpOfAnMpPotionThatEnds) {
  User u;
  u.hold(consumable(1, Battle::At::HP, 300, hp_state));
  u.hold(consumable(51, Battle::At::MP, 32, mp_state), 3, slot + 1);
  u.use();
  u.use(t0 + 20s, slot + 1);
  Items::brew(u.registry, 2000);
  const auto cleared = u.packets<SrvClearStatus>();
  ASSERT_EQ(1u, cleared.size());
  EXPECT_EQ(1u, cleared[0].second->get_status());  // the HP potion still going
  EXPECT_EQ((std::vector<int16_t>{42}), cleared[0].second->get_values());
}

TEST(UseItem, APotionThatEndsLeavesTheOtherStatesShown) {
  User u;
  auto& states = u.registry.emplace<Component::States>(u.me);
  Effects::apply(states, Effects::Kind::INC_DEFENCE, false, {1, 1, 10, Effects::Clock::now() + 1h});
  u.hold(consumable(1, Battle::At::HP, 300, hp_state));
  u.use();
  Items::brew(u.registry, 6000);
  const auto cleared = u.packets<SrvClearStatus>();
  ASSERT_EQ(1u, cleared.size());
  EXPECT_EQ(Effects::flag(Effects::Kind::INC_DEFENCE), cleared[0].second->get_status());
}

TEST(UseItem, AFullDrinkerEndsItsPotion) {
  User u;
  u.registry.get<Component::Life>(u.me).hp = 960;
  u.hold(consumable(1, Battle::At::HP, 300, hp_state));
  u.use();
  Items::brew(u.registry, 1000);
  EXPECT_EQ(1000, u.hp());
  EXPECT_FALSE(u.registry.all_of<Component::Potions>(u.me));
}

TEST(UseItem, TheDeadDrinkNothing) {
  User u;
  u.hold(consumable(1, Battle::At::HP, 300, hp_state));
  u.use();
  u.registry.get<Component::Life>(u.me).hp = 0;
  Items::brew(u.registry, 1000);
  EXPECT_EQ(0, u.hp());
  EXPECT_FALSE(u.registry.all_of<Component::Potions>(u.me));
}

TEST(UseItem, ALowerPotionDoesNotReplaceAHigherOne) {
  User u;
  u.hold(consumable(2, Battle::At::HP, 600, better_hp_state));
  u.hold(consumable(1, Battle::At::HP, 300, hp_state), 3, slot + 1);
  u.use();
  // Used, but the better one goes on.
  EXPECT_TRUE(u.use(t0 + 20s, slot + 1));
  EXPECT_EQ(better_hp_state, u.registry.get<Component::Potions>(u.me).hp->status);
}
