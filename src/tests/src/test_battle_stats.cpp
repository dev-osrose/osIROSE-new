#include "gtest/gtest.h"

#include "combat/battle_stats.h"
#include "components/basic_info.h"
#include "components/battle_stats.h"
#include "components/computed_values.h"
#include "components/inventory.h"
#include "components/item.h"
#include "components/level.h"
#include "components/life.h"
#include "components/magic.h"
#include "components/stats.h"
#include "kit/test_kit.h"

// A player's battle stats from its stats and gear (the client's Cal_*
// functions). The numbers are worked out by hand.

using namespace RoseCommon;

namespace {
constexpr uint16_t no_job = 0;
constexpr uint16_t knight = 121;
constexpr uint16_t full_life = 1000;
constexpr uint16_t worn_out = 0;
constexpr uint8_t refine = 2;

ItemDef def(ItemType type, uint16_t subtype, uint16_t id) {
  ItemDef item;
  item.type = type;
  item.subtype = subtype;
  item.id = id;
  return item;
}

// A one-handed sword: power 7, quality 24, +3 attack.
ItemDef sword() {
  auto item = def(ItemType::ITEM_WEAPON_R, ItemSubType::ONEH_SWORD, 1);
  item.atk = 7;
  item.quality = 24;
  item.range = 150;
  item.attack_speed = 9;
  item.bonuses = {{Battle::At::ATTACK, 3}};
  return item;
}

ItemDef armour() {
  auto item = def(ItemType::ITEM_ARMOR, 121, 2);
  item.def = 5;
  item.resistance = 2;
  return item;
}

ItemDef staff() {
  auto item = def(ItemType::ITEM_WEAPON_R, ItemSubType::STAFF, 5);
  item.atk = 20;
  item.magic = 1;
  return item;
}

// Level 10, STR DEX INT CON 15, SENSE 10.
Entity fighter(Registry& registry, uint16_t job) {
  using namespace Component;
  const auto entity = registry.create();
  BasicInfo info{};
  info.job = job;
  registry.emplace<BasicInfo>(entity, info);
  registry.emplace<Level>(entity).level = 10;
  Stats stats{};
  stats.str = stats.dex = stats.int_ = stats.con = 15;
  stats.sense = 10;
  registry.emplace<Stats>(entity, stats);
  registry.emplace<Inventory>(entity);
  registry.emplace<ComputedValues>(entity);
  registry.emplace<Life>(entity);
  registry.emplace<Magic>(entity);
  return entity;
}

Entity wear(Registry& registry, Entity who, size_t slot, const ItemDef& item, uint16_t life = full_life) {
  const auto entity = registry.create();
  Component::Item worn{};
  worn.life = life;
  worn.durability = slot == EquippedPosition::WEAPON_R ? 35 : 40;
  worn.refine = refine;
  worn.count = 1;
  registry.emplace<Component::Item>(entity, worn);
  registry.emplace<ItemDef>(entity, item);
  registry.get<Component::Inventory>(who).items[slot] = entity;
  return entity;
}

std::shared_ptr<const GameData> data_with_grade(GameData::Grade grade) {
  auto data = std::make_shared<GameData>();
  data->grades[refine] = grade;
  return data;
}
}  // namespace

TEST(BattleStats, BareHandedAndUnarmoured) {
  auto registry = TestKit::registry();
  const auto me = fighter(registry, no_job);
  const auto f = Battle::player(registry, me);
  EXPECT_FALSE(f.magic);
  // 15 * 0.5 + 15 * 0.3 + 10 * 0.2 = 14; (25 * 0.5 + 15) = 27.5
  EXPECT_EQ(14, f.attack);
  EXPECT_EQ(27, f.hit);
  // 20 * 0.35 + 25 * 0.7 = 24.5; 20 * 0.6 + 25 * 0.8 = 32
  EXPECT_EQ(24, f.defence);
  EXPECT_EQ(32, f.resistance);
  // (28.5 + 3 + 10) * 0.4 = 16.6; 10 + 35 * 0.2 = 17
  EXPECT_EQ(16, f.avoid);
  EXPECT_EQ(17, f.critical);
  // 14 * sqrt(36) * 2.36 + 30 = 228.24; 14 * 3 + 60
  EXPECT_EQ(228, Battle::max_hp(registry, me));
  EXPECT_EQ(102, Battle::max_mp(registry, me));
}

TEST(BattleStats, ASwordAndArmourOnASecondJob) {
  auto registry = TestKit::registry();
  const auto me = fighter(registry, knight);
  wear(registry, me, EquippedPosition::WEAPON_R, sword());
  wear(registry, me, EquippedPosition::ARMOR, armour());
  const auto f = Battle::player(registry, me);
  // 13.25 + 7 * 29.75 / 30 = 20.19, + 3 from the sword, + 30 second job
  EXPECT_EQ(53, f.attack);
  // 20 + (int)(14.4 + 28)
  EXPECT_EQ(62, f.hit);
  // (5 + 7 + 17.5) + 25; (2 + 12 + 20) + 20
  EXPECT_EQ(54, f.defence);
  EXPECT_EQ(54, f.resistance);
  // 16 + armour durability 40 * 0.3 + the armour's refine 2
  EXPECT_EQ(30, f.avoid);
  // 15 * sqrt(38) * 3.5 + 30 = 353.6, + 300 second job
  EXPECT_EQ(653, Battle::max_hp(registry, me));
}

TEST(BattleStats, AWornOutWeaponKeepsItsFormulaButAddsNothing) {
  auto registry = TestKit::registry();
  const auto me = fighter(registry, no_job);
  wear(registry, me, EquippedPosition::WEAPON_R, sword(), worn_out);
  const auto f = Battle::player(registry, me);
  // The sword's formula with no power and no bonus: 13.25.
  EXPECT_EQ(13, f.attack);
  // Hits as bare hands.
  EXPECT_EQ(27, f.hit);
}

TEST(BattleStats, AStaffCasts) {
  auto registry = TestKit::registry();
  const auto me = fighter(registry, no_job);
  wear(registry, me, EquippedPosition::WEAPON_R, staff());
  const auto f = Battle::player(registry, me);
  EXPECT_TRUE(f.magic);
  // (6 + 6 + 2) + 20 * (0.75 + 29) / 30 = 33.83
  EXPECT_EQ(33, f.attack);
}

TEST(BattleStats, RefineGradesAddToAttackHitDefenceAndResistance) {
  auto plain_registry = TestKit::registry();
  const auto plain_me = fighter(plain_registry, no_job);
  wear(plain_registry, plain_me, EquippedPosition::WEAPON_R, sword());
  wear(plain_registry, plain_me, EquippedPosition::ARMOR, armour());
  const auto plain = Battle::player(plain_registry, plain_me);

  auto registry = TestKit::registry(data_with_grade({6, 14, 7, 1, 2}));
  const auto me = fighter(registry, no_job);
  wear(registry, me, EquippedPosition::WEAPON_R, sword());
  wear(registry, me, EquippedPosition::ARMOR, armour());
  const auto refined = Battle::player(registry, me);
  // (7 + 6) * 29.75 / 30 = 12.9 instead of 6.9: 6 more.
  EXPECT_EQ(6, refined.attack - plain.attack);
  EXPECT_EQ(14, refined.hit - plain.hit);
  // Only the armour defends and resists.
  EXPECT_EQ(7, refined.defence - plain.defence);
  EXPECT_EQ(1, refined.resistance - plain.resistance);
}

TEST(BattleStats, ArrowsAddHalfTheirQualityToABowsAttack) {
  auto registry = TestKit::registry();
  const auto me = fighter(registry, no_job);
  auto bow = def(ItemType::ITEM_WEAPON_R, ItemSubType::BOW, 3);
  bow.atk = 20;
  wear(registry, me, EquippedPosition::WEAPON_R, bow);
  const auto without = Battle::player(registry, me).attack;
  auto arrows = def(ItemType::ITEM_ETC, 431, 4);
  arrows.quality = 40;
  wear(registry, me, FIRST_BULLET_SLOT + BulletType::ARROW, arrows);
  const auto with = Battle::player(registry, me).attack;
  // 40 * 0.5, give or take the rounding of the rest.
  EXPECT_GE(with - without, 19);
  EXPECT_LE(with - without, 20);
}

TEST(BattleStats, ASocketedGemAddsItsBonuses) {
  constexpr uint16_t gem_id = 301;
  auto gem = def(ItemType::ITEM_ETC_GEM, 411, gem_id);
  gem.gem_bonuses = {{Battle::At::ATTACK, 7}};
  auto registry = TestKit::registry(TestKit::game_data({gem}));
  const auto me = fighter(registry, no_job);
  const auto piece = wear(registry, me, EquippedPosition::ARMOR, armour());
  const auto without = Battle::player(registry, me).attack;
  auto& worn = registry.get<Component::Item>(piece);
  worn.hasSocket = true;
  worn.gemOpt = gem_id;
  EXPECT_EQ(without + 7, Battle::player(registry, me).attack);
  // A broken piece adds nothing, its gem neither.
  worn.life = worn_out;
  EXPECT_EQ(without, Battle::player(registry, me).attack);
}

TEST(BattleStats, ItemBonusesRaiseTheStatsTheFormulasUse) {
  auto registry = TestKit::registry();
  const auto me = fighter(registry, no_job);
  const auto before = Battle::player(registry, me);
  auto ring = def(ItemType::ITEM_RING, 171, 7);
  ring.bonuses = {{Battle::At::STR, 10}, {Battle::At::MAX_HP, 50}};
  wear(registry, me, EquippedPosition::RING, ring);
  // STR 25 bare handed: 12.5 + 4.5 + 2 = 19.
  EXPECT_EQ(19, Battle::player(registry, me).attack);
  EXPECT_EQ(before.hit, Battle::player(registry, me).hit);
  // 14 * 6 * 2.36 + 50 + 50.
  EXPECT_EQ(298, Battle::max_hp(registry, me));
}

// On a cart the arms part fights: machine gun arms (power 100, reach 2800,
// quality 30), a ride part adding 5 attack.
namespace {
ItemDef arms() {
  auto item = def(ItemType::ITEM_RIDING, 551, 311);
  item.atk = 100;
  item.range = 2800;
  item.quality = 30;
  return item;
}

Entity rider(Registry& registry, bool armed, uint16_t arms_life) {
  const auto me = fighter(registry, no_job);
  registry.get<Component::ComputedValues>(me).moveMode = MoveMode::DRIVE;
  if (armed) wear(registry, me, EquippedPosition::WEAPON_R, sword());
  wear(registry, me, RidingItem::ARMS, arms(), arms_life);
  return me;
}
}  // namespace

TEST(BattleStats, OnACartTheArmsAddToTheWeaponsAttack) {
  auto registry = TestKit::registry();
  // int(13.25 + 107 * 29.75 / 60) * 1.033; the sword's own +3 does not count.
  EXPECT_EQ(68, Battle::player(registry, rider(registry, true, full_life)).attack);
  // Bare handed: half the arms' power.
  EXPECT_EQ(64, Battle::player(registry, rider(registry, false, full_life)).attack);
  // Worn-out arms add nothing.
  EXPECT_EQ(16, Battle::player(registry, rider(registry, true, worn_out)).attack);
  const auto me = rider(registry, true, full_life);
  auto part = def(ItemType::ITEM_RIDING, 551, 402);
  part.bonuses = {{Battle::At::ATTACK, 5}};
  wear(registry, me, RidingItem::OPTION, part);
  EXPECT_EQ(73, Battle::player(registry, me).attack);
}

TEST(BattleStats, OnACartTheArmsAim) {
  auto registry = TestKit::registry();
  // int(25 * 0.8) + 10 * 0.5 + int(30 * 1.2).
  EXPECT_EQ(61, Battle::player(registry, rider(registry, true, full_life)).hit);
  EXPECT_EQ(0, Battle::player(registry, rider(registry, true, worn_out)).hit);
}

TEST(BattleStats, AMonsterFightsWithItsRow) {
  const auto m = Battle::monster({12, 30, 40, 50, 60, 70, true});
  EXPECT_TRUE(m.magic);
  EXPECT_EQ(30, m.attack);
  EXPECT_EQ(40, m.hit);
  EXPECT_EQ(50, m.defence);
  EXPECT_EQ(60, m.resistance);
  EXPECT_EQ(70, m.avoid);
  // Get_CRITICAL: level * 0.8.
  EXPECT_EQ(9, m.critical);
}

TEST(BattleStats, RefreshKeepsMaxHpAndMpAndTheComponent) {
  auto registry = TestKit::registry();
  const auto me = fighter(registry, knight);
  wear(registry, me, EquippedPosition::WEAPON_R, sword());
  registry.get<Component::Life>(me).hp = 5000;
  Battle::refresh(registry, me);
  EXPECT_EQ(653, registry.get<Component::Life>(me).maxHp);
  // Health above the new maximum comes down to it.
  EXPECT_EQ(653, registry.get<Component::Life>(me).hp);
  EXPECT_EQ(Battle::max_mp(registry, me), registry.get<Component::Magic>(me).maxMp);
  EXPECT_EQ(Battle::player(registry, me).attack, registry.get<Component::BattleStats>(me).attack);
}
