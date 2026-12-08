#include "gtest/gtest.h"

#include "components/destination.h"
#include "components/target.h"
#include "kit/ai_kit.h"
#include "srv_attack.h"

// The script's attacks (SetCMD_RUNnATTACK): whom, shown to those near, and
// calling others in.

using namespace AiKit;
using Systems::Ai::Event;
using RoseCommon::Packet::SrvAttack;

namespace {
Registry with(const std::string& conditions, const std::string& action) {
  return AiKit::registry(script(pattern("Damaged", conditions, "[" + action + "]")));
}

void hit(Registry& registry, Entity mob, Entity by) {
  Systems::Ai::react(registry, mob, Event::Damaged, by, 5, t0, fixed(1));
}

Entity target(const Registry& registry, Entity mob) {
  const auto* t = registry.try_get<Component::Target>(mob);
  return t ? t->target : entt::null;
}

std::vector<const SrvAttack*> attacks(Registry& registry) {
  std::vector<const SrvAttack*> found;
  for (const auto& m : registry.ctx<Outbox>().messages) {
    if (const auto* p = dynamic_cast<const SrvAttack*>(m.packet.get())) {
      EXPECT_EQ(Outbox::To::Nearby, m.to);
      found.push_back(p);
    }
  }
  return found;
}

const std::string scan_two = R"([{"Type": "SelectNearestCharacterByType", "Distance": 20, "IsAllied": false,
    "MinimumLevelDifference": -99, "MaxmimumLevelDifference": 99, "CharacterCount": 2}])";
}  // namespace

TEST(AiAttacks, TheAttackerIsAttackedAndEveryoneNearSeesIt) {
  auto registry = with("[]", R"({"Type": "AttackTargetCharacter"})");
  const auto mob = awake(registry, 5, 10000, 10000);
  registry.emplace<Component::Destination>(mob, 0.f, 0.f, int16_t{0}, uint16_t{0});
  const auto attacker = AiKit::player(registry, 9, 11000, 10500);
  hit(registry, mob, attacker);
  EXPECT_EQ(attacker, target(registry, mob));
  EXPECT_FALSE(registry.all_of<Component::Destination>(mob));
  const auto shown = attacks(registry);
  ASSERT_EQ(1u, shown.size());
  EXPECT_EQ(5, shown[0]->get_attackerId());
  EXPECT_EQ(9, shown[0]->get_defenderId());
  EXPECT_EQ(11000.f, shown[0]->get_x());
  EXPECT_EQ(10500.f, shown[0]->get_y());
  EXPECT_EQ(static_cast<uint16_t>(std::hypot(1000.f, 500.f)), shown[0]->get_distance());
  // Already on it: nothing new.
  hit(registry, mob, attacker);
  EXPECT_EQ(1u, attacks(registry).size());
}

TEST(AiAttacks, NotTheDeadNorItself) {
  auto registry = with("[]", R"({"Type": "AttackTargetCharacter"})");
  const auto mob = awake(registry, 5, 10000, 10000);
  const auto dead = AiKit::player(registry, 9, 11000, 10000);
  registry.get<Component::Life>(dead).hp = 0;
  hit(registry, mob, dead);
  hit(registry, mob, mob);
  EXPECT_FALSE(registry.all_of<Component::Target>(mob));
  EXPECT_TRUE(attacks(registry).empty());
}

TEST(AiAttacks, TheNearestAndTheSelectedOfAScan) {
  auto nearest = with(scan_two, R"({"Type": "AttackNearestCharacter"})");
  const auto mob = awake(nearest, 5, 10000, 10000);
  const auto first = AiKit::player(nearest, 9, 10500, 10000);
  AiKit::player(nearest, 10, 11000, 10000);
  hit(nearest, mob, entt::null);
  EXPECT_EQ(first, target(nearest, mob));

  auto selected = with(scan_two, R"({"Type": "AttackSelectedCharacter"})");
  const auto other = awake(selected, 5, 10000, 10000);
  AiKit::player(selected, 9, 10500, 10000);
  const auto second = AiKit::player(selected, 10, 11000, 10000);
  hit(selected, other, entt::null);
  EXPECT_EQ(second, target(selected, other));
}

TEST(AiAttacks, ThePlayerWithTheMostOrTheLeastOfAnAbility) {
  const auto by = [](bool least) {
    return std::string(R"({"Type": "MoveToNearbyCharacterByAbility", "Distance": 15, "Ability": "Level", "More": )") +
           (least ? "true" : "false") + "}";
  };
  auto most = with("[]", by(false));
  const auto mob = awake(most, 5, 10000, 10000);
  AiKit::player(most, 9, 10500, 10000, 20);
  const auto strongest = AiKit::player(most, 10, 11000, 10000, 30);
  AiKit::player(most, 11, 11000, 10000, 30);  // as strong, further
  AiKit::player(most, 12, 12600, 10000, 90);  // too far
  awake(most, 6, 10100, 10000, 99);           // a monster: an ally
  hit(most, mob, entt::null);
  EXPECT_EQ(strongest, target(most, mob));

  auto least = with("[]", by(true));
  const auto other = awake(least, 5, 10000, 10000);
  const auto weakest = AiKit::player(least, 9, 10500, 10000, 20);
  AiKit::player(least, 10, 11000, 10000, 30);
  hit(least, other, entt::null);
  EXPECT_EQ(weakest, target(least, other));
}

TEST(AiAttacks, ItsKindJoinsIn) {
  auto registry = with("[]", R"({"Type": "AttackTargetUsingAlliedMonsters", "Distance": 20})");
  const auto mob = awake(registry, 5, 10000, 10000);
  const auto kin = awake(registry, 6, 11000, 10000);
  const auto stranger = awake(registry, 7, 11000, 10000);
  registry.get<Component::Mob>(stranger).id = 2;
  const auto far = awake(registry, 8, 12001, 10000);
  const auto busy = awake(registry, 10, 11000, 10000);
  const auto other_target = AiKit::player(registry, 20, 11000, 11000);
  registry.emplace<Component::Target>(busy, other_target);
  const auto attacker = AiKit::player(registry, 9, 10500, 10000);
  registry.emplace<Component::Target>(mob, attacker);
  hit(registry, mob, attacker);
  EXPECT_EQ(attacker, target(registry, kin));
  EXPECT_TRUE(target(registry, stranger) == entt::null);
  EXPECT_TRUE(target(registry, far) == entt::null);
  EXPECT_EQ(other_target, target(registry, busy));
}

TEST(AiAttacks, UpToSoManyIdleMonstersJoinInNearestFirst) {
  auto registry = with("[]", R"({"Type": "AttackTargetUsingNumberOfMonsters", "Distance": 20, "Count": 2})");
  const auto mob = awake(registry, 5, 10000, 10000);
  const auto third = awake(registry, 6, 11500, 10000);
  const auto first = awake(registry, 7, 10500, 10000);
  const auto second = awake(registry, 8, 11000, 10000);
  registry.get<Component::Mob>(second).id = 2;  // any kind
  const auto attacker = AiKit::player(registry, 9, 10500, 10000);
  hit(registry, mob, attacker);  // no target yet: nobody is called
  EXPECT_TRUE(target(registry, first) == entt::null);
  registry.emplace<Component::Target>(mob, attacker);
  hit(registry, mob, attacker);
  EXPECT_EQ(attacker, target(registry, first));
  EXPECT_EQ(attacker, target(registry, second));
  EXPECT_TRUE(target(registry, third) == entt::null);
}

// As the original with no AI data: hit, a monster turns on its attacker.
TEST(AiAttacks, WithoutAnyScriptsMonstersFightBack) {
  auto none = AiKit::registry("[]");
  const auto mob = monster(none, 5, 10000, 10000);
  const auto attacker = AiKit::player(none, 9, 10500, 10000);
  Systems::Ai::damaged(none, mob, attacker, 5, t0, fixed(1));
  EXPECT_EQ(attacker, target(none, mob));

  // With scripts, one without its own does nothing.
  auto some = AiKit::registry(script(pattern("Stop", "[]", "[]")));
  const auto other = monster(some, 5, 10000, 10000);
  Systems::Ai::damaged(some, other, AiKit::player(some, 9, 10500, 10000), 5, t0, fixed(1));
  EXPECT_TRUE(target(some, other) == entt::null);
}
