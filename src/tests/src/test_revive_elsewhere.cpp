#include "gtest/gtest.h"

#include "cli_revive_req.h"
#include "combat/revive.h"
#include "components/basic_info.h"
#include "components/life.h"
#include "components/position.h"
#include "components/revive_point.h"
#include "components/states.h"
#include "skills/effects.h"
#include "isc_revive_protection.h"
#include "kit/test_kit.h"
#include "outbox.h"
#include "skills/control.h"

// Revived onto a PvP map another map server runs: the protection goes with
// the character, through the character server to that map, which gives it
// when the character arrives.

using namespace std::chrono_literals;
using RoseCommon::Packet::CliReviveReq;
using RoseCommon::Packet::IscReviveProtection;

namespace {
bool is_protected(const Registry& registry, Entity e) { return Control::has_state(registry, e, Effects::Kind::REVIVE); }

// A character on map 1 (no PvP), its revive point saved on map 2 (PvP).
struct Dying {
  std::unique_ptr<EntitySystem> es;
  Entity me = entt::null;

  explicit Dying(uint8_t pvp_there) {
    auto data = std::make_shared<GameData>();
    data->planets = {{1, 1}, {2, 1}};
    data->pvp = {{2, pvp_there}};
    es = TestKit::entity_system(data);
    me = TestKit::character(*es, 7);
    es->registry().get<Component::Position>(me).spawn = 2;
    es->registry().emplace<Component::RevivePoint>(me, 510000.f, 510000.f);
    es->registry().get<Component::Life>(me).hp = 0;
  }
  std::vector<const Outbox::Message*> sent_on() const {
    std::vector<const Outbox::Message*> found;
    for (const auto& m : es->registry().ctx<Outbox>().messages) {
      if (dynamic_cast<const IscReviveProtection*>(m.packet.get())) found.push_back(&m);
    }
    return found;
  }
};
}  // namespace

TEST(ReviveElsewhere, OntoAnotherPvpMapTheProtectionGoesThere) {
  Dying d(2);
  Battle::revive(*d.es, d.me, CliReviveReq::create(CliReviveReq::SAVE_POSITION));
  const auto sent = d.sent_on();
  ASSERT_EQ(1u, sent.size());
  EXPECT_EQ(Outbox::To::OtherMap, sent[0]->to);
  EXPECT_EQ(2, sent[0]->map);
  const auto& told = dynamic_cast<const IscReviveProtection&>(*sent[0]->packet);
  EXPECT_EQ(7u, told.get_charId());
  EXPECT_EQ(30000u, told.get_ms());
}

TEST(ReviveElsewhere, NotOntoAMapWithoutPvpNorForTheLiving) {
  Dying none(0);
  Battle::revive(*none.es, none.me, CliReviveReq::create(CliReviveReq::SAVE_POSITION));
  EXPECT_TRUE(none.sent_on().empty());
  Dying living(2);
  living.es->registry().get<Component::Life>(living.me).hp = 50;
  Battle::revive(*living.es, living.me, CliReviveReq::create(CliReviveReq::SAVE_POSITION));
  EXPECT_TRUE(living.sent_on().empty());
}

TEST(ReviveElsewhere, TheMapThereProtectsItOnArrival) {
  auto es = TestKit::entity_system();
  auto& registry = es->registry();
  Battle::revived_elsewhere(*es, entt::null, IscReviveProtection::create(7, 30000));
  const auto other = TestKit::character(*es, 8);
  Battle::arrived(registry, other);
  EXPECT_FALSE(is_protected(registry, other));
  const auto me = TestKit::character(*es, 7);
  Battle::arrived(registry, me);
  EXPECT_TRUE(is_protected(registry, me));
  // Once only.
  registry.remove<Component::States>(me);
  Battle::arrived(registry, me);
  EXPECT_FALSE(is_protected(registry, me));
}

TEST(ReviveElsewhere, NotFromAClientNorOnceRunOut) {
  auto es = TestKit::entity_system();
  auto& registry = es->registry();
  const auto me = TestKit::character(*es, 7);
  Battle::revived_elsewhere(*es, me, IscReviveProtection::create(7, 30000));  // a client's
  Battle::arrived(registry, me);
  EXPECT_FALSE(is_protected(registry, me));
  Battle::revived_elsewhere(*es, entt::null, IscReviveProtection::create(7, 0));  // run out
  Battle::arrived(registry, me);
  EXPECT_FALSE(is_protected(registry, me));
}
