#include "gtest/gtest.h"

#include "combat/battle_stats.h"
#include "combat/speed.h"
#include "combat/swing.h"
#include "kit/test_kit.h"
#include "skills/effects.h"
#include "skills/state_system.h"
#include "srv_clear_status.h"
#include "srv_speed_changed.h"

// States in a player's numbers, and their end.

using namespace Effects;
using namespace std::chrono_literals;
using RoseCommon::MoveMode;

namespace {
const Clock::time_point start{};

struct Buffed {
  std::unique_ptr<EntitySystem> es = TestKit::entity_system();
  Registry& registry = es->registry();
  Entity me = TestKit::character(*es, 1);
  void put(uint16_t kind, int32_t value, std::chrono::milliseconds lasts = 1000ms) {
    apply(registry.get_or_emplace<Component::States>(me), kind, false, {1, 2, value, start + lasts});
  }
};
}  // namespace

TEST(States, BuffsAndDebuffsChangeTheBattleStatsNeverBelowTen) {
  Buffed b;
  const auto plain = Battle::player(b.registry, b.me);
  b.put(Kind::INC_ATTACK, 20);
  b.put(Kind::DEC_DEFENCE, 100000);
  b.put(Kind::INC_HIT, 7);
  const auto buffed = Battle::player(b.registry, b.me);
  EXPECT_EQ(plain.attack + 20, buffed.attack);
  EXPECT_EQ(10, buffed.defence);
  EXPECT_EQ(plain.hit + 7, buffed.hit);
  // With any state on, each is held at 10 at least.
  EXPECT_EQ(std::max(plain.avoid, 10), buffed.avoid);
}

TEST(States, MaxHpMpAndTheAttackSpeed) {
  Buffed b;
  const auto hp = Battle::max_hp(b.registry, b.me), mp = Battle::max_mp(b.registry, b.me);
  const auto speed = Battle::attack_speed(b.registry, b.me);
  b.put(Kind::INC_MAX_HP, 100);
  b.put(Kind::INC_MAX_MP, 50);
  b.put(Kind::INC_ATTACK_SPEED, 15);
  EXPECT_EQ(hp + 100, Battle::max_hp(b.registry, b.me));
  EXPECT_EQ(mp + 50, Battle::max_mp(b.registry, b.me));
  EXPECT_EQ(speed + 15, Battle::attack_speed(b.registry, b.me));
}

TEST(States, TheRunSpeedButNotACartsNorWhatOthersAreTold) {
  Buffed b;
  auto& mode = b.registry.get<Component::ComputedValues>(b.me).moveMode;
  mode = MoveMode::RUN;
  const auto run = Battle::move_speed(b.registry, b.me);
  b.put(Kind::INC_MOVE_SPEED, 50);
  EXPECT_EQ(run + 50, Battle::move_speed(b.registry, b.me));
  EXPECT_EQ(run, Battle::base_run_speed(b.registry, b.me));
  mode = MoveMode::DRIVE;
  EXPECT_EQ(Battle::base_run_speed(b.registry, b.me), Battle::move_speed(b.registry, b.me));
}

TEST(States, AnEndedStateIsClearedForThoseInViewAndTheLimitsComeBack) {
  Buffed b;
  Battle::refresh(b.registry, b.me);
  const auto hp = b.registry.get<Component::Life>(b.me).maxHp;
  b.put(Kind::INC_MAX_HP, 100, 100ms);
  b.put(Kind::INC_ATTACK, 5, 500ms);
  Battle::refresh(b.registry, b.me);
  EXPECT_EQ(hp + 100, b.registry.get<Component::Life>(b.me).maxHp);
  auto& outbox = b.registry.ctx<Outbox>();
  outbox.messages.clear();
  Effects::expire_all(b.registry, start + 50ms);
  EXPECT_TRUE(outbox.messages.empty());
  Effects::expire_all(b.registry, start + 100ms);
  EXPECT_EQ(hp, b.registry.get<Component::Life>(b.me).maxHp);
  const RoseCommon::Packet::SrvClearStatus* cleared = nullptr;
  bool speeds = false;
  for (const auto& m : outbox.messages) {
    if (const auto* p = dynamic_cast<const RoseCommon::Packet::SrvClearStatus*>(m.packet.get())) {
      cleared = p;
      EXPECT_EQ(Outbox::To::Nearby, m.to);
    }
    speeds |= dynamic_cast<const RoseCommon::Packet::SrvSpeedChanged*>(m.packet.get()) != nullptr;
  }
  ASSERT_TRUE(cleared);
  EXPECT_EQ(flag(Kind::INC_ATTACK), cleared->get_status());
  EXPECT_TRUE(cleared->get_values().empty());
  EXPECT_TRUE(speeds);
}

TEST(States, GettingOnACartTakesTheGoodStatesOff) {
  Buffed b;
  b.put(Kind::INC_ATTACK, 20);
  b.put(Kind::DEC_ATTACK, 5);
  Effects::clear_all_good(b.registry.get<Component::States>(b.me));
  EXPECT_EQ(flag(Kind::DEC_ATTACK), flags(b.registry.get<Component::States>(b.me)));
}
