#include "gtest/gtest.h"

#include "cli_attack.h"
#include "combat/combat.h"
#include "components/combat.h"
#include "components/destination.h"
#include "components/target.h"
#include "kit/ai_kit.h"

#include <chrono>
#include <cmath>

// A player told to attack goes after its target wherever it goes and stands
// to swing once in reach (the original's ProcCMD_ATTACK and Goto_TARGET), as
// its client does by itself. Not doing so left the player where the target
// was at the click: the client swung, the server never did.

namespace {
constexpr float here = 520000;
constexpr uint32_t tick = 50;

struct Chase {
  std::unique_ptr<EntitySystem> es = TestKit::entity_system();
  Entity player = TestKit::character(*es, 1, here, here);
  Entity mob = AiKit::monster(es->registry(), 2, here + 1000, here);

  float gap() const { return Combat::get_range_to(*es, player, mob); }
  float reach() const { return es->get_component<Component::ComputedValues>(player).attackRange; }
  bool swung_at() const { return es->has_component<Component::Combat>(mob); }

  // The map's 50 ms round for the player: walk, then fight.
  void run(int ticks) {
    for (int i = 0; i < ticks && !swung_at(); ++i) {
      es->move_walkers(std::chrono::milliseconds{tick});
      Combat::update(*es, player, tick);
    }
  }
};
}  // namespace

TEST(AttackChase, APlayerFollowsATargetThatMovedAndSwingsOnArrival) {
  Chase c;
  Combat::attack(*c.es, c.player, RoseCommon::Packet::CliAttack::create(2));
  ASSERT_TRUE(c.es->has_component<Component::Destination>(c.player));
  // The monster wanders off before the player gets there.
  c.es->update_position(c.mob, here + 1600, here + 400);

  c.run(200);

  EXPECT_TRUE(c.swung_at());
  EXPECT_LE(c.gap(), c.reach());
}

TEST(AttackChase, AnAttackInReachEndsAWalk) {
  Chase c;
  c.es->update_position(c.mob, here + 100, here);
  // Walking off somewhere when the player attacks what is next to it.
  c.es->registry().emplace_or_replace<Component::Destination>(c.player, here - 3000, here, int16_t{0}, uint16_t{3000});
  Combat::attack(*c.es, c.player, RoseCommon::Packet::CliAttack::create(2));

  for (int i = 0; i < 40; ++i) {
    c.es->move_walkers(std::chrono::milliseconds{tick});
    Combat::update(*c.es, c.player, tick);
  }

  EXPECT_TRUE(c.swung_at());
  EXPECT_FALSE(c.es->has_component<Component::Destination>(c.player));
  EXPECT_LE(c.gap(), c.reach());
}

TEST(AttackChase, NoChaseAfterTheTargetIsDropped) {
  Chase c;
  Combat::attack(*c.es, c.player, RoseCommon::Packet::CliAttack::create(2));
  c.es->remove_component<Component::Target>(c.player);
  c.es->remove_component<Component::Destination>(c.player);

  Combat::update(*c.es, c.player, tick);

  EXPECT_FALSE(c.es->has_component<Component::Destination>(c.player));
}
