#include "gtest/gtest.h"

#include "kit/skill_kit.h"
#include "skills/skill_effect.h"

// What a skill does to a player, roll by roll.

using namespace SkillEffect;
using namespace std::chrono_literals;
namespace Kind = Effects::Kind;

namespace {
const Effects::Clock::time_point start{};

Roll roll(int32_t dice, int32_t caster_int = 0) { return {100, caster_int, 1, 1000, 0, dice}; }

SkillRow with_state(uint16_t kind, uint16_t status, uint16_t ability, int32_t value, int32_t rate) {
  auto r = SkillKit::row(kind);
  r.states[0] = status;
  r.duration = 10;
  r.changes[0] = {ability, value, rate};
  return r;
}
}  // namespace

TEST(SkillEffect, TheAdjustedValueIsTheClients) {
  // 10 % of 80 and 15 × (15 + 300) / 315: 8 + 15; 20 % of 400.
  EXPECT_EQ(23, adjusted(80, 10, 15, 15));
  EXPECT_EQ(80, adjusted(400, 20, 0, 0));
  // As a short: 100000 is -31072.
  EXPECT_EQ(-31072, adjusted(100000, 100, 0, 0));
}

TEST(SkillEffect, AGoodStateTakesTheCastersValueAndLastsTheSkillsTime) {
  SkillKit::Caster c(SkillKit::data());
  const auto attack = Battle::player(c.registry, c.me).attack;
  const auto up = with_state(8, SkillKit::attack_up, Battle::At::ATTACK, 15, 10);
  EXPECT_EQ(1, on_player(c.registry, c.me, 5, up, roll(1, 15), start));
  const auto& state = c.states().by_kind.at(Kind::INC_ATTACK);
  EXPECT_EQ(adjusted(attack, 10, 15, 15), state.value);
  EXPECT_EQ(5, state.skill);
  EXPECT_EQ(SkillKit::attack_up, state.status);
  EXPECT_EQ(start + 10s, state.ends_at);
  EXPECT_EQ(1, state_bits(up));
}

TEST(SkillEffect, ABadStateTakesTheBadRoll) {
  SkillKit::Caster c(SkillKit::data());
  auto slow = with_state(9, SkillKit::slow, Battle::At::SPEED, 0, 20);
  // 10 × (200 + 0 + 20) / (1000 × 0.6 + 5) ≈ 3.6.
  slow.success_ratio = 10;
  EXPECT_EQ(0, on_player(c.registry, c.me, 5, slow, roll(4), start));
  EXPECT_EQ(1, on_player(c.registry, c.me, 5, slow, roll(3), start));
  EXPECT_TRUE(c.states().by_kind.contains(Kind::DEC_MOVE_SPEED));
}

TEST(SkillEffect, AnInstantChangeNeverKillsNorHealsPastTheLimit) {
  SkillKit::Caster c(SkillKit::data());
  auto drain = SkillKit::row(SkillRow::self_instant);
  drain.changes[0] = {Battle::At::HP, -500000, 0};
  EXPECT_EQ(1, on_player(c.registry, c.me, 5, drain, roll(1), start));
  EXPECT_EQ(1, c.hp());
  drain.changes[0].value = 30000;
  on_player(c.registry, c.me, 5, drain, roll(1), start);
  EXPECT_EQ(c.registry.get<Component::Life>(c.me).maxHp, c.hp());
  auto mana = SkillKit::row(SkillRow::self_instant);
  mana.changes[1] = {Battle::At::MP, -30000, 0};
  EXPECT_EQ(2, on_player(c.registry, c.me, 5, mana, roll(1), start));
  EXPECT_EQ(0, c.mp());
}

TEST(SkillEffect, AClearAllEndsStates) {
  SkillKit::Caster c(SkillKit::data());
  on_player(c.registry, c.me, 5, with_state(9, SkillKit::slow, Battle::At::SPEED, 0, 20), roll(1), start);
  auto clear = SkillKit::row(SkillRow::target_instant);
  clear.states[0] = SkillKit::clear_all;
  EXPECT_EQ(1, on_player(c.registry, c.me, 6, clear, roll(1), start + 100ms));
  auto& states = c.registry.get<Component::States>(c.me);
  EXPECT_EQ(std::vector<uint16_t>{Kind::DEC_MOVE_SPEED}, Effects::expire(states, start + 100ms));
}

TEST(SkillEffect, PoisonTakesTheStatusRowsValue) {
  auto d = SkillKit::data();
  d->statuses[75] = {Kind::POISONED, true, {{3, 140}}, 1};
  SkillKit::Caster c(d);
  auto poison = SkillKit::row(9);
  poison.states[0] = 75;
  poison.duration = 5;
  on_player(c.registry, c.me, 5, poison, roll(1), start);
  EXPECT_EQ(140, Effects::value(c.states(), Kind::POISONED));
}
