#include "gtest/gtest.h"

#include "components/destination.h"
#include "components/target.h"
#include "kit/ai_kit.h"
#include "srv_move.h"

// Chasing a target out of reach: the AttackMove pattern each step, then after
// it; without a script, back home past the leash.

using namespace AiKit;
using RoseCommon::Packet::SrvMove;

namespace {
void chase(Registry& registry) { Systems::Ai::chase(registry, t0, fixed(1)); }

Entity fighting(Registry& registry, Entity mob, float x, float y) {
  const auto target = AiKit::player(registry, 9, x, y);
  registry.emplace<Component::Target>(mob, target);
  return target;
}
}  // namespace

TEST(AiChase, OutOfReachItRunsAfterItsTargetQuietly) {
  auto registry = AiKit::registry(script(pattern("AttackMove", "[]", set_var0)));
  const auto mob = awake(registry, 5, 10000, 10000);
  fighting(registry, mob, 13000, 10000);
  chase(registry);
  EXPECT_EQ(1, var0(registry, mob));
  ASSERT_TRUE(registry.all_of<Component::Destination>(mob));
  EXPECT_EQ(13000.f, registry.get<Component::Destination>(mob).x);
  EXPECT_EQ(run_speed, registry.get<Component::ComputedValues>(mob).runSpeed);
  EXPECT_TRUE(registry.ctx<Outbox>().messages.empty());
}

TEST(AiChase, InReachItStands) {
  auto registry = AiKit::registry(script(pattern("AttackMove", "[]", set_var0)));
  const auto mob = awake(registry, 5, 10000, 10000);
  fighting(registry, mob, 10100, 10000);
  registry.emplace<Component::Destination>(mob, 10100.f, 10000.f, int16_t{0}, uint16_t{100});
  chase(registry);
  EXPECT_EQ(0, var0(registry, mob));
  EXPECT_FALSE(registry.all_of<Component::Destination>(mob));
  EXPECT_TRUE(registry.all_of<Component::Target>(mob));
}

TEST(AiChase, TheScriptMayCallItOff) {
  auto registry = AiKit::registry(script(pattern("AttackMove", R"([{"Type": "CheckMoveDistance", "Distance": 20}])",
                                                 R"([{"Type": "HaltActions"}])")));
  const auto mob = awake(registry, 5, 10000, 10000);
  registry.get<Component::Position>(mob).x = 11999;
  fighting(registry, mob, 15000, 10000);
  chase(registry);
  EXPECT_TRUE(registry.all_of<Component::Target>(mob));
  EXPECT_TRUE(registry.all_of<Component::Destination>(mob));
  registry.get<Component::Position>(mob).x = 12000;
  chase(registry);
  EXPECT_FALSE(registry.all_of<Component::Target>(mob));
  EXPECT_FALSE(registry.all_of<Component::Destination>(mob));
}

TEST(AiChase, WithoutAScriptItRunsHomePastTheLeash) {
  auto registry = AiKit::registry("[]");
  const auto mob = monster(registry, 5, 10000, 10000);
  registry.get<Component::Position>(mob).x = 13000;
  fighting(registry, mob, 16000, 10000);
  chase(registry);
  EXPECT_TRUE(registry.all_of<Component::Target>(mob));
  registry.get<Component::Position>(mob).x = 13001;
  chase(registry);
  EXPECT_FALSE(registry.all_of<Component::Target>(mob));
  EXPECT_EQ(10000.f, registry.get<Component::Destination>(mob).x);
  const auto& sent = registry.ctx<Outbox>().messages;
  ASSERT_EQ(1u, sent.size());
  const auto* move = dynamic_cast<const SrvMove*>(sent[0].packet.get());
  ASSERT_NE(nullptr, move);
  EXPECT_EQ(SrvMove::RUN, move->get_move_mode());
  EXPECT_EQ(10000.f, move->get_x());
}

TEST(AiChase, ADeadTargetIsDropped) {
  auto registry = AiKit::registry(script(pattern("AttackMove", "[]", set_var0)));
  const auto mob = awake(registry, 5, 10000, 10000);
  const auto target = fighting(registry, mob, 13000, 10000);
  registry.get<Component::Life>(target).hp = 0;
  chase(registry);
  EXPECT_FALSE(registry.all_of<Component::Target>(mob));
  EXPECT_FALSE(registry.all_of<Component::Destination>(mob));
  EXPECT_EQ(0, var0(registry, mob));
}

TEST(AiChase, PlayersAreNotChased) {
  auto registry = AiKit::registry("[]");
  const auto player = AiKit::player(registry, 8, 10000, 10000);
  registry.emplace<Component::ComputedValues>(player);
  fighting(registry, player, 13000, 10000);
  chase(registry);
  EXPECT_FALSE(registry.all_of<Component::Destination>(player));
}
