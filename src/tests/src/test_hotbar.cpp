#include "gtest/gtest.h"

#include "hotbar.h"
#include "kit/test_kit.h"
#include "srv_hotbar_set_icon_reply.h"

// Setting hotbar icons.

using namespace RoseCommon::Packet;
using Request = CliHotbarSetIconReq;

namespace {
Request icon(uint8_t index, Request::HotbarIconType type, uint16_t id) {
  Request::HotbarIcon shown;
  shown.set_icon_type(type);
  shown.set_icon_id(id);
  return Request::create(index, shown);
}

struct Bar {
  std::unique_ptr<EntitySystem> es = TestKit::entity_system();
  Registry& registry = es->registry();
  Entity me = TestKit::character(*es, 501);

  const SrvSelectCharReply::HotbarItem& slot(size_t index) { return registry.get<Component::Hotbar>(me).items[index]; }
  std::vector<const SrvHotbarSetIconReply*> replies() {
    std::vector<const SrvHotbarSetIconReply*> found;
    for (const auto& m : registry.ctx<Outbox>().messages) {
      if (const auto* p = dynamic_cast<const SrvHotbarSetIconReply*>(m.packet.get()); p && m.to == Outbox::To::Entity) {
        found.push_back(p);
      }
    }
    return found;
  }
};
}  // namespace

TEST(Hotbar, AnIconIsSetAnsweredAndKept) {
  Bar b;
  Hotbars::set_icon(*b.es, b.me, icon(5, Request::SKILL, 3));
  EXPECT_EQ(Request::SKILL, b.slot(5).get_type());
  EXPECT_EQ(3, b.slot(5).get_slotId());
  const auto replies = b.replies();
  ASSERT_EQ(1u, replies.size());
  EXPECT_EQ(5, replies[0]->get_index());
  EXPECT_EQ(SrvHotbarSetIconReply::SKILL, replies[0]->get_icon().get_icon_type());
  EXPECT_EQ(3, replies[0]->get_icon().get_icon_id());
}

TEST(Hotbar, AnEmptyIconClearsTheSlot) {
  Bar b;
  Hotbars::set_icon(*b.es, b.me, icon(31, Request::ITEM, 12));
  Hotbars::set_icon(*b.es, b.me, icon(31, static_cast<Request::HotbarIconType>(0), 0));
  EXPECT_EQ(0, b.slot(31).get_type());
  EXPECT_EQ(0, b.slot(31).get_slotId());
  EXPECT_EQ(2u, b.replies().size());
}

TEST(Hotbar, SlotsAndKindsTheClientDoesNotHaveAreRefused) {
  Bar b;
  Hotbars::set_icon(*b.es, b.me, icon(32, Request::ITEM, 12));
  Hotbars::set_icon(*b.es, b.me, icon(0, static_cast<Request::HotbarIconType>(7), 12));
  EXPECT_TRUE(b.replies().empty());
  EXPECT_EQ(0, b.slot(0).get_type());
}
