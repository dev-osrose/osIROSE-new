#include "gtest/gtest.h"

#include "cli_attack.h"
#include "cli_revive_req.h"
#include "combat/combat.h"
#include "combat/revive.h"
#include "components/combat.h"
#include "components/states.h"
#include "components/target.h"
#include "kit/test_kit.h"
#include "pk.h"
#include "skills/control.h"
#include "skills/effects.h"
#include "skills/state_system.h"
#include "srv_clear_status.h"

#include <algorithm>

// Players fighting players with PK on, death by a player, and revive
// protection.

using RoseCommon::Packet::CliReviveReq;

namespace {
namespace Kind = Effects::Kind;
// Revive protection's status row (ING_REVIVE).
constexpr uint16_t revive_status = 57;

bool is_protected(const Registry& registry, Entity entity) { return Control::has_state(registry, entity, Kind::REVIVE); }

struct Duel {
  std::unique_ptr<EntitySystem> es;
  Entity a;
  Entity b;
};

// Two players on map 1 a metre apart, on rival teams; `pvp` the map's
// PvpState.
Duel duel(uint8_t pvp) {
  auto data = std::make_shared<GameData>();
  data->pvp = {{1, pvp}};
  Duel d{TestKit::entity_system(data), entt::null, entt::null};
  d.a = TestKit::character(*d.es, 9, 520000, 520000);
  d.b = TestKit::character(*d.es, 10, 520100, 520000);
  d.es->registry().get<Component::BasicInfo>(d.b).teamId = 110;
  return d;
}

void hit(Duel& d, Entity attacker, Entity victim, int32_t damage) {
  auto& registry = d.es->registry();
  registry.get_or_emplace<Component::Combat>(victim).damage_.emplace_back(
      0, registry.get<Component::BasicInfo>(attacker).id, damage);
  Combat::update(*d.es, victim, 0);
}

void revive(Duel& d, Entity entity) {
  auto request = CliReviveReq::create(CliReviveReq::REVIVE_POSITION);
  Battle::revive(*d.es, entity, request);
}
}  // namespace

TEST(PkFights, PlayersSwingAtPlayersOnlyWithPkOn) {
  for (const auto& [pvp, swings] : {std::pair<uint8_t, bool>{0, false}, {2, true}}) {
    auto d = duel(pvp);
    d.es->registry().emplace<Component::Target>(d.a, d.b);
    Combat::update(*d.es, d.a, 0);
    EXPECT_EQ(swings, d.es->registry().all_of<Component::Combat>(d.b)) << int{pvp};
  }
}

TEST(PkFights, KilledByAPlayerCostsNoExperience) {
  auto d = duel(2);
  auto& level = d.es->registry().get<Component::Level>(d.b);
  level.xp = 5000;
  hit(d, d.a, d.b, 1000);
  EXPECT_EQ(0, d.es->registry().get<Component::Life>(d.b).hp);
  EXPECT_EQ(5000u, level.xp);
}

TEST(PkFights, RevivedOnAPvpMapNothingHurtsItForThirtySeconds) {
  auto d = duel(1);
  auto& registry = d.es->registry();
  registry.get<Component::Life>(d.b).hp = 0;
  const auto revived_at = Effects::Clock::now();
  revive(d, d.b);
  ASSERT_TRUE(is_protected(registry, d.b));
  // A state like any other: status 57, shown to those around.
  const auto& state = registry.get<Component::States>(d.b).by_kind.at(Kind::REVIVE);
  EXPECT_EQ(revive_status, state.status);
  EXPECT_NE(0u, Effects::flags(registry.get<Component::States>(d.b)) & Effects::flag(Kind::REVIVE));
  const auto hp = registry.get<Component::Life>(d.b).hp;
  hit(d, d.a, d.b, 10);
  EXPECT_EQ(hp, registry.get<Component::Life>(d.b).hp);
  Effects::expire_all(registry, revived_at + 29s);
  EXPECT_TRUE(is_protected(registry, d.b));
  registry.ctx<Outbox>().messages.clear();
  Effects::expire_all(registry, revived_at + 31s);
  EXPECT_FALSE(is_protected(registry, d.b));
  const auto& sent = registry.ctx<Outbox>().messages;
  EXPECT_EQ(1, std::ranges::count(sent, RoseCommon::ePacketType::PAKWC_CLEAR_STATUS,
                                  [](const auto& m) { return m.packet->get_type(); }));
  hit(d, d.a, d.b, 10);
  EXPECT_EQ(hp - 10, registry.get<Component::Life>(d.b).hp);
}

TEST(PkFights, AttackingEndsIt) {
  auto d = duel(1);
  auto& registry = d.es->registry();
  registry.get<Component::Life>(d.b).hp = 0;
  revive(d, d.b);
  ASSERT_TRUE(is_protected(registry, d.b));
  registry.emplace<Component::Target>(d.b, d.a);
  Combat::update(*d.es, d.b, 0);
  EXPECT_TRUE(registry.all_of<Component::Combat>(d.a));  // it swung
  // Gone at the next expiry, which tells those around.
  Effects::expire_all(registry, Effects::Clock::now());
  EXPECT_FALSE(is_protected(registry, d.b));
}

TEST(PkFights, OnlyTheDeadRevivedOnAPvpMap) {
  auto none = duel(0);
  none.es->registry().get<Component::Life>(none.b).hp = 0;
  revive(none, none.b);
  EXPECT_FALSE(is_protected(none.es->registry(), none.b));
  auto living = duel(2);
  revive(living, living.b);
  EXPECT_FALSE(is_protected(living.es->registry(), living.b));
}

// Basic attacks are checked as skills are: not on an ally.
TEST(PkFights, AnAttackOnAnAllyIsRefused) {
  auto d = duel(0);
  Combat::attack(*d.es, d.a, RoseCommon::Packet::CliAttack::create(10));
  EXPECT_FALSE(d.es->registry().all_of<Component::Target>(d.a));
  auto on = duel(2);
  Combat::attack(*on.es, on.a, RoseCommon::Packet::CliAttack::create(10));
  EXPECT_TRUE(on.es->registry().all_of<Component::Target>(on.a));
}
