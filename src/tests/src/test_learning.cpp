#include "gtest/gtest.h"

#include "hotbar.h"
#include "items/consumables.h"
#include "kit/item_kit.h"
#include "kit/test_kit.h"
#include "skills/learning.h"
#include "srv_hotbar_set_icon_reply.h"
#include "srv_skill_level_reply.h"

// What the player is told of its skills: level-ups, skill books, forgotten
// skills and their hotbar icons.

using namespace RoseCommon::Packet;

namespace {
constexpr uint16_t skill_book = 314;
constexpr size_t bag = 12;

SkillRow row(uint16_t family, uint16_t level, uint32_t points) {
  SkillRow r;
  r.kind = 3;
  r.family = family;
  r.level = level;
  r.points = points;
  r.page = 1;
  return r;
}

struct Learner {
  std::unique_ptr<EntitySystem> es = TestKit::entity_system([] {
    auto d = std::make_shared<GameData>();
    d->skills[100] = row(100, 1, 1);
    d->skills[101] = row(100, 2, 2);
    return d;
  }());
  Registry& registry = es->registry();
  Entity me = TestKit::character(*es, 1);
  uint32_t& points = registry.get<Component::BasicInfo>(me).skillPoints;

  template <typename P>
  std::vector<const P*> sent() {
    std::vector<const P*> found;
    for (const auto& m : registry.ctx<Outbox>().messages) {
      if (const auto* p = dynamic_cast<const P*>(m.packet.get()); p && m.to == Outbox::To::Entity) found.push_back(p);
    }
    return found;
  }
  Entity book(uint16_t skill) {
    auto def = ItemKit::def(RoseCommon::ItemType::ITEM_CONSUMABLE, skill_book, 7);
    def.add_stat_value = skill;
    return ItemKit::put(registry, me, bag, def);
  }
};
}  // namespace

TEST(Learning, ASkillGoesUpALevelAndThePlayerIsTold) {
  Learner l;
  Skillset::grant(l.registry, l.me, 100);
  l.points = 2;
  Skillset::level_request(*l.es, l.me, CliSkillLevelReq::create(30).set_next_index(101));
  const auto replies = l.sent<SrvSkillLevelReply>();
  ASSERT_EQ(1u, replies.size());
  EXPECT_EQ(SrvSkillLevelReply::SUCCEEDED, replies[0]->get_result());
  EXPECT_EQ(30, replies[0]->get_slot());
  EXPECT_EQ(101, replies[0]->get_id());
  EXPECT_EQ(0, replies[0]->get_points());
}

TEST(Learning, ARefusedLevelUpNamesTheSkillStillThere) {
  Learner l;
  Skillset::grant(l.registry, l.me, 100);
  Skillset::level_request(*l.es, l.me, CliSkillLevelReq::create(30).set_next_index(101));
  const auto replies = l.sent<SrvSkillLevelReply>();
  ASSERT_EQ(1u, replies.size());
  EXPECT_EQ(SrvSkillLevelReply::NO_POINTS, replies[0]->get_result());
  EXPECT_EQ(100, replies[0]->get_id());
}

TEST(Learning, ASkillBookTeachesItsSkillAndIsUsedUp) {
  Learner l;
  l.points = 1;
  l.book(100);
  EXPECT_TRUE(Items::use_item(*l.es, l.me, bag, Items::Clock::now()));
  EXPECT_EQ(100, l.registry.get<Component::Skills>(l.me).skills[30].get_id());
  const auto told = l.sent<SrvSkillLearn>();
  ASSERT_EQ(1u, told.size());
  EXPECT_EQ(SrvSkillLearn::SUCCEEDED, told[0]->get_result());
  EXPECT_EQ(30, told[0]->get_slot());
  EXPECT_EQ(100, told[0]->get_id());
  EXPECT_EQ(0, told[0]->get_points());
  EXPECT_TRUE(ItemKit::at(l.registry, l.me, bag) == entt::null);
}

TEST(Learning, ABookThatCannotTeachIsKept) {
  Learner l;
  l.book(100);
  EXPECT_FALSE(Items::use_item(*l.es, l.me, bag, Items::Clock::now()));
  const auto told = l.sent<SrvSkillLearn>();
  ASSERT_EQ(1u, told.size());
  EXPECT_EQ(SrvSkillLearn::NO_POINTS, told[0]->get_result());
  EXPECT_TRUE(ItemKit::at(l.registry, l.me, bag) != entt::null);
}

TEST(Learning, AForgottenSkillTakesItsHotbarIconsOff) {
  Learner l;
  Skillset::grant(l.registry, l.me, 100);
  auto& bar = l.registry.get<Component::Hotbar>(l.me).items;
  bar[4].set_type(CliHotbarSetIconReq::SKILL);
  bar[4].set_slotId(30);
  bar[5].set_type(CliHotbarSetIconReq::ITEM);
  bar[5].set_slotId(30);
  Skillset::forgot(l.registry, l.me, *Skillset::forget(l.registry, l.me, 100));
  const auto told = l.sent<SrvSkillLearn>();
  ASSERT_EQ(1u, told.size());
  EXPECT_EQ(SrvSkillLearn::DELETE, told[0]->get_result());
  EXPECT_EQ(30, told[0]->get_slot());
  EXPECT_EQ(0, bar[4].get_type());
  EXPECT_EQ(CliHotbarSetIconReq::ITEM, bar[5].get_type());
  const auto icons = l.sent<SrvHotbarSetIconReply>();
  ASSERT_EQ(1u, icons.size());
  EXPECT_EQ(4, icons[0]->get_index());
  EXPECT_EQ(0, icons[0]->get_icon().get_icon_type());
}
