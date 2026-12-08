#include "gtest/gtest.h"

#include "components/caller.h"
#include "components/destination.h"
#include "components/mob.h"
#include "components/target.h"
#include "kit/ai_kit.h"
#include "kit/gm_kit.h"
#include "kit/npc_kit.h"
#include "systems/ai.h"

// Monsters with an owner (Get_CALLER): the one that called them in, while
// it lives on the same map. The owner conditions and actions of the AI
// scripts, and /mon's owned monsters.

using Systems::Ai::Event;

namespace {
constexpr uint16_t monster_id = 900, owner_id = 2, prey_id = 901, npc = 77;

struct Pack {
  explicit Pack(const std::string& conditions, const std::string& actions = AiKit::set_var0)
      : registry(AiKit::registry(AiKit::script(AiKit::pattern("Stop", conditions, actions)))) {
    Systems::Ai::awaken(registry, mob, 1, AiKit::t0, AiKit::fixed(1));
  }
  Registry registry;
  Entity mob = AiKit::monster(registry, monster_id, 520000, 520000);
  Entity owner = AiKit::player(registry, owner_id, 524000, 520000);  // 40 m away
  void own() { registry.emplace<Component::Caller>(mob, owner); }
  void stop() { Systems::Ai::react(registry, mob, Event::Stop, entt::null, 0, AiKit::t0, AiKit::fixed(1)); }
  bool holds() {
    stop();
    return AiKit::var0(registry, mob) == 1;
  }
};
}  // namespace

TEST(Owners, CheckOwnerHoldsWithoutALivingOwnerHere) {
  const auto check = R"([{"Type": "CheckOwner"}])";
  EXPECT_TRUE(Pack(check).holds());
  {
    Pack p(check);
    p.own();
    EXPECT_FALSE(p.holds());
  }
  {
    Pack p(check);
    p.own();
    p.registry.get<Component::Life>(p.owner).hp = 0;
    EXPECT_TRUE(p.holds());
  }
  {
    Pack p(check);
    p.own();
    p.registry.get<Component::Position>(p.owner).map = 2;
    EXPECT_TRUE(p.holds());
  }
  {
    Pack p(check);
    p.own();
    p.registry.destroy(p.owner);
    EXPECT_TRUE(p.holds());
  }
}

TEST(Owners, CheckOwnerTargetAndDistance) {
  {
    Pack p(R"([{"Type": "CheckOwnerTarget"}])");
    p.own();
    EXPECT_FALSE(p.holds());
  }
  {
    Pack p(R"([{"Type": "CheckOwnerTarget"}])");
    p.own();
    const auto prey = AiKit::monster(p.registry, prey_id, 526000, 520000);
    p.registry.emplace<Component::Target>(p.owner, prey);
    EXPECT_TRUE(p.holds());
  }
  const auto further = [](int meters) {
    Pack p(R"([{"Type": "CheckDistanceBetweenOwner", "Distance": )" + std::to_string(meters) +
           R"(, "Operator": "MoreThan"}])");
    p.own();
    return p.holds();
  };
  EXPECT_TRUE(further(30));
  EXPECT_FALSE(further(50));
  EXPECT_FALSE(Pack(R"([{"Type": "CheckDistanceBetweenOwner", "Distance": 1, "Operator": "MoreThan"}])").holds());
}

TEST(Owners, MoveNearOwnerRunsAFifthShortOfIt) {
  Pack p("[]", R"([{"Type": "MoveNearOwner"}])");
  p.own();
  p.stop();
  ASSERT_TRUE(p.registry.all_of<Component::Destination>(p.mob));
  const auto& to = p.registry.get<Component::Destination>(p.mob);
  EXPECT_FLOAT_EQ(524000 - 800, to.x);  // 40 m apart: 8 m short on each axis
  EXPECT_FLOAT_EQ(520000 - 800, to.y);
}

TEST(Owners, AttackOwnerIfNotAllyTakesItsOwnersTarget) {
  {
    Pack p("[]", R"([{"Type": "AttackOwnerIfNotAlly"}])");
    p.own();
    const auto prey = AiKit::player(p.registry, prey_id, 521000, 520000);
    p.registry.emplace<Component::Target>(p.owner, prey);
    p.stop();
    ASSERT_TRUE(p.registry.all_of<Component::Target>(p.mob));
    EXPECT_EQ(prey, p.registry.get<Component::Target>(p.mob).target);
  }
  {
    Pack p("[]", R"([{"Type": "AttackOwnerIfNotAlly"}])");
    p.own();
    const auto kin = AiKit::monster(p.registry, prey_id, 521000, 520000);
    p.registry.emplace<Component::Target>(p.owner, kin);
    p.stop();
    EXPECT_FALSE(p.registry.all_of<Component::Target>(p.mob));
  }
}

TEST(Owners, MonSpawnsMonstersOwnedByTheGmOrAPlayerHere) {
  auto es = NpcKit::entity_system(TestKit::game_data(), NpcKit::row(npc, {{"level", 10}, {"hp", 20}}));
  auto& registry = es->registry();
  const auto gm = GmKit::character(*es, 1, GmKit::gm);
  const auto other = TestKit::character(*es, owner_id, 530000, 520000);
  const auto owned_by = [&](Entity owner) {
    size_t n = 0;
    for (const auto [e, mob, caller] : registry.view<const Component::Mob, const Component::Caller>().each()) {
      n += caller.owner == owner;
    }
    return n;
  };
  EXPECT_EQ("2 of monster 77 spawned around you, yours", GmKit::say(*es, gm, "/mon 77 2 mine"));
  EXPECT_EQ(2u, owned_by(gm));
  EXPECT_EQ("1 of monster 77 spawned around Player2, theirs", GmKit::say(*es, gm, "/mon 77 1 Player2"));
  EXPECT_EQ(1u, owned_by(other));
  for (const auto [e, mob, caller, pos] :
       registry.view<const Component::Mob, const Component::Caller, const Component::Position>().each()) {
    if (caller.owner == other) EXPECT_NEAR(530000, pos.x, 500);
  }
  EXPECT_EQ("Character Nobody is not on this map", GmKit::say(*es, gm, "/mon 77 1 Nobody"));
  EXPECT_EQ("1 of monster 77 spawned around you", GmKit::say(*es, gm, "/mon 77"));
}
