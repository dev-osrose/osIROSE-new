#include "gtest/gtest.h"

#include "combat/battle_stats.h"
#include "combat/combat.h"
#include "combat/swing.h"
#include "components/basic_info.h"
#include "components/battle_stats.h"
#include "components/character_graphics.h"
#include "components/combat.h"
#include "components/computed_values.h"
#include "components/inventory.h"
#include "components/item.h"
#include "components/level.h"
#include "components/life.h"
#include "components/mob.h"
#include "components/position.h"
#include "components/target.h"
#include "dataconsts.h"
#include "kit/test_kit.h"

// The swing clock: how fast a fighter swings (the weapon's speed, the attack
// motion's length) and when, the left-over time of each swing carried into
// the next.

using namespace RoseCommon;
using Battle::NextSwing;

namespace {
constexpr int64_t tick = 50;

NextSwing next(int64_t until, int64_t on_time) { return {until, on_time}; }

ItemDef weapon(uint16_t id, uint16_t speed, uint16_t range) {
  ItemDef item;
  item.type = ItemType::ITEM_WEAPON_R;
  item.subtype = ItemSubType::ONEH_SWORD;
  item.id = id;
  item.attack_speed = speed;
  item.range = range;
  item.motion_type = 1;
  return item;
}

Entity fighter(Registry& registry) {
  using namespace Component;
  const auto entity = registry.create();
  registry.emplace<BasicInfo>(entity);
  registry.emplace<Level>(entity).level = 10;
  registry.emplace<Stats>(entity);
  registry.emplace<Inventory>(entity);
  registry.emplace<ComputedValues>(entity);
  registry.emplace<CharacterGraphics>(entity);
  return entity;
}

void wear(Registry& registry, Entity who, size_t slot, const ItemDef& def) {
  const auto item = registry.create();
  Component::Item worn{};
  worn.life = 1000;
  worn.count = 1;
  registry.emplace<Component::Item>(item, worn);
  registry.emplace<ItemDef>(item, def);
  registry.get<Component::Inventory>(who).items[slot] = item;
}
}  // namespace

TEST(Swing, ASwingLastsTheMotionAtTheAttackSpeed) {
  // Without a motion: the stand-in second.
  EXPECT_EQ(1000, Battle::swing_period(std::nullopt, 100));
  EXPECT_EQ(869, Battle::swing_period(std::nullopt, 115));
  EXPECT_EQ(100000, Battle::swing_period(std::nullopt, 0));
  // A 57 frame motion at 30 frames a second, at speed 80.
  EXPECT_EQ(2375, Battle::swing_period(GameData::Timing{57, 30}, 80));
}

TEST(Swing, BackToBackSwingsKeepTheirTime) {
  // Due at 869, made on the tick at 900: the next is due at 1738.
  EXPECT_EQ(next(1738, 1738), Battle::next_swing(869, 900, 869));
  // A whole tick and a ms late (the tick read its clock late).
  EXPECT_EQ(next(2351, 2351), Battle::next_swing(1201, 1252, 1150));
  // Made the moment it was due.
  EXPECT_EQ(next(2300, 2300), Battle::next_swing(1150, 1150, 1150));
}

TEST(Swing, TicksALittleOffTheirStepKeepTheTime) {
  // Ticks 0, 1 or 2 ms after each 50 ms step. A swing due at 1201 that the
  // tick at 1200 misses comes on the one at 1251, a whole tick late.
  const int64_t period = 1150;
  std::optional<NextSwing> due;
  std::vector<int64_t> swung;
  for (int64_t k = 1; k < 2000; ++k) {
    const int64_t now = k * tick + k % 3;
    if (due && now < due->until) continue;
    due = Battle::next_swing(due ? std::optional<int64_t>(due->on_time) : std::nullopt, now, period);
    swung.push_back(now);
  }
  const int64_t end = swung[0] + static_cast<int64_t>(swung.size()) * period;
  EXPECT_EQ(next(end, end), *due);
}

TEST(Swing, AfterAPauseOrAtFirstTheTimeCountsFromNow) {
  EXPECT_EQ(next(1869, 1869), Battle::next_swing(std::nullopt, 1000, 869));
  EXPECT_EQ(next(1838, 1838), Battle::next_swing(std::nullopt, 969, 869));
}

TEST(Swing, ARunLateAfterAStallCatchesUpALittleEachSwing) {
  // Due at 869, made 300 ms late: the next comes 100 ms short of a period,
  // still behind the run's time (1738), and so on until it is on time again.
  EXPECT_EQ(next(1938, 1738), Battle::next_swing(869, 1169, 869));
  EXPECT_EQ(next(2719, 2607), Battle::next_swing(1738, 1950, 869));
  EXPECT_EQ(next(3519, 3476), Battle::next_swing(2607, 2750, 869));
  EXPECT_EQ(next(4345, 4345), Battle::next_swing(3476, 3550, 869));
}

TEST(Swing, ARunStalledLongerThanAPeriodGoesOnFromItsNextTime) {
  // The swings it missed are not made up.
  EXPECT_EQ(next(7200, 6900), Battle::next_swing(1150, 6150, 1150));
  EXPECT_EQ(next(7150, 6900), Battle::next_swing(1150, 6100, 1150));
}

TEST(Swing, ALateRunNeverSwingsCloserThanTheCatchUpAndGetsBackOnTime) {
  const int64_t period = 869;
  for (int64_t late = 0; late < 3000; late += 7) {
    int64_t on_time = 869, now = 869 + late;
    for (int i = 0; i < 20; ++i) {
      const auto n = Battle::next_swing(on_time, now, period);
      const int64_t at = (n.until + tick - 1) / tick * tick;
      EXPECT_GE(at - now, period - Battle::catch_up) << "late " << late;
      on_time = n.on_time;
      now = at;
    }
    EXPECT_LT(now - on_time, tick) << "late " << late;
  }
}

TEST(Swing, AttackSpeedComesFromTheWeapon) {
  auto registry = TestKit::registry();
  const auto me = fighter(registry);
  // Bare hands are speed 8: 1500 / 13.
  EXPECT_EQ(115, Battle::attack_speed(registry, me));
  wear(registry, me, EquippedPosition::WEAPON_R, weapon(1, 9, 150));
  EXPECT_EQ(107, Battle::attack_speed(registry, me));
  // What the gear adds to it counts.
  auto ring = weapon(2, 0, 0);
  ring.type = ItemType::ITEM_RING;
  ring.bonuses = {{Battle::At::ATTACK_SPEED, 10}};
  wear(registry, me, EquippedPosition::RING, ring);
  EXPECT_EQ(117, Battle::attack_speed(registry, me));
  // Never below 30.
  wear(registry, me, EquippedPosition::WEAPON_R, weapon(3, 100, 150));
  registry.get<Component::Inventory>(me).items[EquippedPosition::RING] = entt::null;
  EXPECT_EQ(30, Battle::attack_speed(registry, me));
}

TEST(Swing, ReachIsTheWeaponsRangePlusABodysWidth) {
  auto registry = TestKit::registry();
  const auto me = fighter(registry);
  // Bare hands reach 100.
  EXPECT_FLOAT_EQ(220.f, Battle::attack_range(registry, me));
  wear(registry, me, EquippedPosition::WEAPON_R, weapon(1, 9, 150));
  EXPECT_FLOAT_EQ(270.f, Battle::attack_range(registry, me));
  // On a cart the arms reach, or 70 without them.
  registry.get<Component::ComputedValues>(me).moveMode = MoveMode::DRIVE;
  EXPECT_FLOAT_EQ(190.f, Battle::attack_range(registry, me));
  auto arms = weapon(311, 0, 2800);
  arms.type = ItemType::ITEM_RIDING;
  wear(registry, me, RidingItem::ARMS, arms);
  EXPECT_FLOAT_EQ(2920.f, Battle::attack_range(registry, me));
  // A monster's reach grows with its size.
  EXPECT_FLOAT_EQ(190.f + 0.56f * 120.f, Battle::scaled_range(190, 56));
}

TEST(Swing, TheAttackMotionFollowsTheWeaponAndTheBody) {
  auto data = std::make_shared<GameData>();
  data->motions.types.resize(GameData::Motions::attack_action + 1);
  data->motions.types[GameData::Motions::attack_action] = {9, 1};
  data->motions.avatar[9] = {{27, 30}, {28, 30}};
  data->motions.avatar[1] = {{43, 30}, {46, 30}};
  data->motions.npc_attacks[2] = {57, 30};
  auto registry = TestKit::registry(data);
  const auto me = fighter(registry);
  EXPECT_EQ(27, Battle::attack_motion(registry, me)->frame_count);
  // Odd races are female.
  registry.get<Component::CharacterGraphics>(me).race = 1;
  EXPECT_EQ(28, Battle::attack_motion(registry, me)->frame_count);
  wear(registry, me, EquippedPosition::WEAPON_R, weapon(1, 9, 150));
  EXPECT_EQ(46, Battle::attack_motion(registry, me)->frame_count);

  const auto monster = registry.create();
  registry.emplace<Component::Mob>(monster, uint16_t{2}, uint16_t{0});
  EXPECT_EQ(57, Battle::attack_motion(registry, monster)->frame_count);
  registry.get<Component::Mob>(monster).id = 99;
  EXPECT_FALSE(Battle::attack_motion(registry, monster));
}

// In the attack loop, a minute of 50 ms ticks at speed 115 (869 ms a swing,
// no motion data) is 69 swings: each swing's left-over time is carried. The
// old clock started each wait afresh on the tick, 900 ms a swing: 67.
TEST(Swing, TheAttackLoopCarriesTheLeftOverTime) {
  auto es = TestKit::entity_system();
  auto& registry = es->registry();
  const auto me = TestKit::character(*es, 1);
  registry.get<Component::ComputedValues>(me).atkSpeed = 115;
  registry.get<Component::ComputedValues>(me).attackRange = 220.f;
  registry.emplace<Component::BattleStats>(me).hit = 500;  // never a miss
  const auto monster = registry.create();
  Component::BasicInfo info{};
  info.id = 100;
  info.teamId = Teams::monster;  // as create_mob
  registry.emplace<Component::BasicInfo>(monster, info);
  registry.emplace<Component::Mob>(monster);
  registry.emplace<Component::Level>(monster).level = 1;
  registry.emplace<Component::Life>(monster, 1000000, 1000000);
  registry.emplace<Component::Position>(monster, 520100.f, 520000.f, uint16_t{0}, uint16_t{1}, uint16_t{1});
  registry.emplace<Component::Target>(me, monster);
  size_t swings = 0;
  for (int k = 0; k < 60000 / tick; ++k) {
    Combat::update(*es, me, tick);
    if (auto* queued = registry.try_get<Component::Combat>(monster)) {
      swings += queued->damage_.size();
      queued->damage_.clear();
    }
  }
  EXPECT_EQ(69u, swings);
}

// Out of reach the run stops: the first swing after closing in counts its
// time from then.
TEST(Swing, AChaseBreaksTheRun) {
  auto es = TestKit::entity_system();
  auto& registry = es->registry();
  const auto me = TestKit::character(*es, 1);
  registry.get<Component::ComputedValues>(me).atkSpeed = 100;
  registry.get<Component::ComputedValues>(me).attackRange = 220.f;
  registry.emplace<Component::BattleStats>(me).hit = 500;
  const auto monster = registry.create();
  Component::BasicInfo info{};
  info.id = 100;
  info.teamId = Teams::monster;  // as create_mob
  registry.emplace<Component::BasicInfo>(monster, info);
  registry.emplace<Component::Mob>(monster);
  registry.emplace<Component::Level>(monster).level = 1;
  registry.emplace<Component::Life>(monster, 1000000, 1000000);
  auto& at = registry.emplace<Component::Position>(monster, 520100.f, 520000.f, uint16_t{0}, uint16_t{1}, uint16_t{1});
  registry.emplace<Component::Target>(me, monster);
  const auto swung = [&] {
    Combat::update(*es, me, tick);
    auto* queued = registry.try_get<Component::Combat>(monster);
    const bool hit = queued && !queued->damage_.empty();
    if (queued) queued->damage_.clear();
    return hit;
  };
  EXPECT_TRUE(swung());  // at once
  for (int k = 0; k < 19; ++k) EXPECT_FALSE(swung());
  EXPECT_TRUE(swung());  // 1000 ms on
  at.x = 530000.f;       // runs off
  for (int k = 0; k < 30; ++k) EXPECT_FALSE(swung());
  at.x = 520100.f;  // caught up, long after the run's time: swings at once
  EXPECT_TRUE(swung());
  for (int k = 0; k < 19; ++k) EXPECT_FALSE(swung());
  EXPECT_TRUE(swung());
}
