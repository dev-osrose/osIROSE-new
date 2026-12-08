#include "gtest/gtest.h"

#include "kit/test_kit.h"
#include "outbox.h"
#include "srv_remove_object.h"

#include <vector>

// A player who teleports to another map leaves the view of those around it.
// The map took it out of its nearby grid and moved it without telling them,
// and the remove on its delete went to no one (it was out of the grid). Their
// clients kept the avatar; when the player came back, the public client
// failed to load the same model twice ("loadModel(...) failed. already
// exists") and stopped on the assert.

namespace {
// The ids `to` is told to remove.
std::vector<uint16_t> removed_for(EntitySystem& es, Entity to) {
  std::vector<uint16_t> ids;
  for (const auto& m : es.registry().ctx<Outbox>().messages) {
    const auto* p = dynamic_cast<const RoseCommon::Packet::SrvRemoveObject*>(m.packet.get());
    if (p && m.to == Outbox::To::Entity && m.entity == to) ids.push_back(p->get_id());
  }
  return ids;
}

struct ViewOnMapSwitch : ::testing::Test {
  std::unique_ptr<EntitySystem> es = TestKit::entity_system();
  Entity ann = TestKit::character(*es, 10);
  Entity bob = TestKit::character(*es, 11, 520500, 520000);  // 5 m east
};
}  // namespace

TEST_F(ViewOnMapSwitch, ATeleportToAnotherMapTellsWhoSawThePlayer) {
  es->teleport_entity(bob, 526100, 516300, 2);
  EXPECT_EQ(std::vector<uint16_t>{11}, removed_for(*es, ann));
}
