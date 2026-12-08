#include "gtest/gtest.h"

#include "kit/test_kit.h"

#include "character_db.h"
#include "cli_stat_add_req.h"
#include "cli_stop_moving.h"
#include "combat/player.h"
#include "mouse/mouse_cmd.h"

#include <cmath>
#include <limits>

// Indexes and values a client picks, checked before they are used.

TEST(ClientIndexes, OnlyListedCharactersCanBeSelected) {
  const std::vector<uint32_t> characters{11, 12};
  EXPECT_EQ(11u, CharacterDb::in_slot(characters, 0));
  EXPECT_EQ(12u, CharacterDb::in_slot(characters, 1));
  EXPECT_EQ(std::nullopt, CharacterDb::in_slot(characters, 2));  // one past the end: was read
  EXPECT_EQ(std::nullopt, CharacterDb::in_slot({}, 0));
}

TEST(ClientIndexes, AStatPastSenseRaisesNothing) {
  const auto es = TestKit::entity_system();
  const auto player = TestKit::character(*es, 1);
  const auto points = es->get_component<Component::BasicInfo>(player).statPoints;

  for (int stat = 6; stat <= 255; ++stat) {
    Player::add_stat(*es, player, RoseCommon::Packet::CliStatAddReq::create(static_cast<RoseCommon::Packet::CliStatAddReq::Stat>(stat)));
  }

  EXPECT_TRUE(es->registry().ctx<Outbox>().messages.empty());
  EXPECT_EQ(points, es->get_component<Component::BasicInfo>(player).statPoints);
}

// A stop at the grid's far corner used to loop for ever (a uint16_t cell
// counter wrapped); one at NaN reached the grid as an undefined cast.
TEST(ClientIndexes, AStopOffTheGridEnds) {
  const auto es = TestKit::entity_system();
  const auto player = TestKit::character(*es, 1);
  const auto other = TestKit::character(*es, 2);

  // Straight to the grid: a stop that far is no longer believed (movement).
  es->update_position(player, 65.5e6f, 65.5e6f);
  EXPECT_TRUE(es->get_nearby(player).empty());
  es->update_position(player, -1e9f, -1e9f);
  EXPECT_TRUE(es->get_nearby(player).empty());

  const auto before = es->get_component<Component::Position>(player);
  Mouse::stop_moving(*es, player,
                     RoseCommon::Packet::CliStopMoving::create(std::numeric_limits<float>::quiet_NaN(), 1.f, 0));
  EXPECT_EQ(before.x, es->get_component<Component::Position>(player).x);
  (void)other;
}
