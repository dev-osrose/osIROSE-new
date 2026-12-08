#include "gtest/gtest.h"

#include "combat/battle_stats.h"
#include "combat/swing.h"
#include "combat/weight.h"
#include "kit/item_kit.h"
#include "kit/test_kit.h"
#include "skills/learning.h"
#include "skills/passives.h"
#include "srv_speed_changed.h"

// Passive skills in the stats.

using namespace RoseCommon;
using Passive::At::ATTACK_ONE_HAND;
using Passive::At::MAX_HP;
using Passive::At::SPEED_BOW;

namespace {
constexpr uint16_t str = 10;

SkillRow passive(std::initializer_list<SkillRow::Change> changes, uint16_t family) {
  SkillRow r;
  r.kind = SkillRow::passive;
  r.family = family;
  r.level = 1;
  r.page = 1;
  size_t n = 0;
  for (const auto& change : changes) r.changes[n++] = change;
  return r;
}

std::shared_ptr<const GameData> data() {
  auto d = std::make_shared<GameData>();
  d->skills[200] = passive({{str, 10, 0}, {MAX_HP, 0, 50}}, 200);  // the stat only
  d->skills[210] = passive({{str, 4, 0}}, 210);
  d->skills[220] = passive({{MAX_HP, 5, 10}}, 220);
  d->skills[230] = passive({{MAX_HP, 5, 0}}, 230);
  d->skills[240] = passive({{SPEED_BOW, 0, 20}}, 240);
  d->skills[250] = passive({{ATTACK_ONE_HAND, 0, 50}}, 250);
  SkillRow active;
  active.kind = 3;
  active.changes[0] = {MAX_HP, 100, 0};
  active.family = 300;
  active.page = 1;
  d->skills[300] = active;
  return d;
}

struct Fighter {
  std::unique_ptr<EntitySystem> es = TestKit::entity_system(data());
  Registry& registry = es->registry();
  Entity me = TestKit::character(*es, 1);
  Fighter() { registry.emplace<Component::Passives>(me); }
  void learn(uint16_t id, uint16_t slot) {
    auto& skill = registry.get<Component::Skills>(me).skills[slot];
    skill.set_id(id);
    skill.set_level(1);
  }
  void count() { registry.replace<Component::Passives>(me, Passive::of(registry.get<Component::Skills>(me), *data())); }
};
}  // namespace

TEST(Passive, AStatTakesTheFirstChangeOfTheLastPassiveTheRestAddUp) {
  Fighter f;
  f.learn(210, 31);
  f.learn(200, 30);
  f.learn(220, 32);
  f.learn(230, 33);
  f.learn(300, 34);  // not a passive
  const auto p = Passive::of(f.registry.get<Component::Skills>(f.me), *data());
  EXPECT_EQ((std::pair<int32_t, int32_t>{4, 0}), p.values.at(str));
  EXPECT_EQ((std::pair<int32_t, int32_t>{10, 10}), p.values.at(MAX_HP));
}

TEST(Passive, ABonusIsTheValueAndTheRateOfWhatItRaises) {
  Fighter f;
  f.learn(220, 30);
  f.count();
  EXPECT_EQ(5 + 20, Passive::bonus(f.registry, f.me, MAX_HP, 200));
  EXPECT_EQ(200 + 5 + 20, Passive::raise(f.registry, f.me, MAX_HP, 200));
  EXPECT_EQ(0, Passive::bonus(f.registry, f.me, SPEED_BOW, 200));
}

TEST(Passive, StatsAndMaxHpCountPassivesButNoStatOnACart) {
  Fighter f;
  const auto plain = Battle::max_hp(f.registry, f.me);
  f.learn(210, 30);  // STR + 4: max HP + 8
  f.count();
  EXPECT_EQ(plain + 8, Battle::max_hp(f.registry, f.me));
  f.learn(220, 31);  // max HP + 5 + 10 %
  f.count();
  const auto hp = plain + 8;
  EXPECT_EQ(hp + 5 + hp / 10, Battle::max_hp(f.registry, f.me));
  f.registry.get<Component::ComputedValues>(f.me).moveMode = MoveMode::DRIVE;
  EXPECT_EQ(plain + 5 + plain / 10, Battle::max_hp(f.registry, f.me));
}

TEST(Passive, AWeaponsAttackAndSpeedPassives) {
  Fighter f;
  auto sword = ItemKit::def(ItemType::ITEM_WEAPON_R, ItemSubType::ONEH_SWORD, 1);
  sword.attack_speed = 10;
  ItemKit::put(f.registry, f.me, EquippedPosition::WEAPON_R, sword);
  const auto attack = Battle::player(f.registry, f.me).attack;
  f.learn(250, 30);
  f.count();
  EXPECT_EQ(attack + attack / 2, Battle::player(f.registry, f.me).attack);

  Fighter g;
  auto bow = ItemKit::def(ItemType::ITEM_WEAPON_R, ItemSubType::BOW, 2);
  bow.attack_speed = 10;
  ItemKit::put(g.registry, g.me, EquippedPosition::WEAPON_R, bow);
  const auto speed = Battle::attack_speed(g.registry, g.me);  // 1500 / 15
  g.learn(240, 30);
  g.count();
  EXPECT_EQ(20, Battle::passive_attack_speed(g.registry, g.me));
  EXPECT_EQ(speed + 20, Battle::attack_speed(g.registry, g.me));
}

TEST(Passive, LearningAPassiveRaisesTheLimitsAndTellsThoseInViewTheSpeeds) {
  Fighter f;
  Battle::refresh(f.registry, f.me);
  const auto before = f.registry.get<Component::Life>(f.me).maxHp;
  Skillset::grant(f.registry, f.me, 230);
  Skillset::changed(f.registry, f.me);
  EXPECT_EQ(before + 5, f.registry.get<Component::Life>(f.me).maxHp);
  size_t speeds = 0;
  for (const auto& m : f.registry.ctx<Outbox>().messages) {
    if (dynamic_cast<const Packet::SrvSpeedChanged*>(m.packet.get())) {
      ++speeds;
      EXPECT_EQ(Outbox::To::Nearby, m.to);
    }
  }
  EXPECT_EQ(1u, speeds);
  // Nothing changed: nothing told.
  f.registry.ctx<Outbox>().messages.clear();
  Skillset::changed(f.registry, f.me);
  EXPECT_TRUE(f.registry.ctx<Outbox>().messages.empty());
}
