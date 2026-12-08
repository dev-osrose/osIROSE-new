#include "gtest/gtest.h"

#include "components/level.h"
#include "components/magic.h"
#include "components/skills.h"
#include "components/stats.h"
#include "items/make.h"
#include "kit/item_kit.h"
#include "srv_craft_reply.h"
#include "srv_craft_status.h"

// Making items (PAKCS_CRAFT_REQ).

using namespace ItemKit;
using namespace RoseCommon::Packet;
using RoseCommon::ItemType;
using Result = SrvCraftReply::CraftResult;

namespace {
constexpr uint8_t skill_slot = 4;
constexpr uint16_t weapon_making = 2321;
constexpr uint16_t mp = 17;  // AT_MP

RoseCommon::ItemDef item(ItemType type, uint16_t id, uint16_t subtype, uint16_t quality) {
  auto made = def(type, subtype, id);
  made.quality = quality;
  made.is_stackable = type == ItemType::ITEM_ETC;
  return made;
}

// A weapon (8:4, always with a socket) made with making number 11 from skill
// level 1, another (8:5) from level 2; materials of the raw kind 426 (12:51
// quality 30, 12:53 quality 1), another kind (12:52), and 12:187.
std::shared_ptr<GameData> data() {
  auto data = std::make_shared<GameData>();
  auto weapon = item(ItemType::ITEM_WEAPON_R, 4, 211, 32);
  weapon.make_number = 11;
  weapon.skill_level = 1;
  weapon.crafting_id = 501;
  weapon.crafting_difficulty = 20;
  weapon.durability = 40;
  weapon.rarity_type = 1;
  auto harder = weapon;
  harder.id = 5;
  harder.skill_level = 2;
  for (const auto& made : {weapon, harder, item(ItemType::ITEM_ETC, 51, 426, 30), item(ItemType::ITEM_ETC, 53, 426, 1),
                           item(ItemType::ITEM_ETC, 52, 427, 30), item(ItemType::ITEM_ETC, 187, 427, 10),
                           item(ItemType::ITEM_ARMOR, 9, 121, 0)}) {
    data->items[{static_cast<uint8_t>(made.type), made.id}] = made;
  }
  data->products[501] = {426, {{0, 2}, {12187, 1}}};
  data->skills[weapon_making] = {.kind = 2, .level = 1, .power = 11, .costs = {{{mp, 50}, {0, 0}}}};
  return data;
}

struct Maker {
  std::unique_ptr<EntitySystem> es = TestKit::entity_system(data());
  Registry& registry = es->registry();
  Entity me = TestKit::character(*es, 501);

  explicit Maker(int32_t magic, std::vector<std::tuple<size_t, uint16_t, uint32_t>> bag = {{72, 51, 5}, {73, 187, 2}}) {
    registry.get<Component::Level>(me).level = 10;
    auto& stats = registry.get<Component::Stats>(me);
    stats.con = 50;
    stats.sense = 40;
    registry.get<Component::Skills>(me).skills[skill_slot].set_id(weapon_making);
    registry.get<Component::Magic>(me).mp = magic;
    for (const auto& [slot, id, count] : bag) {
      const auto entity = put(registry, me, slot, es->game_data().items.at({ItemType::ITEM_ETC, id}));
      registry.get<Component::Item>(entity).count = count;
    }
  }

  void make(int16_t id) {
    Items::make_item(*es, me, CliCraftReq::create(skill_slot, ItemType::ITEM_WEAPON_R, id, {72, 73, 0, 0}),
                     [](int32_t) { return 1; });
  }
  uint32_t count(size_t slot) {
    const auto entity = at(registry, me, slot);
    return entity == entt::null ? 0 : registry.get<Component::Item>(entity).count;
  }
  int32_t magic() { return registry.get<Component::Magic>(me).mp; }
  template <typename Packet>
  std::vector<const Packet*> got(Outbox::To to = Outbox::To::Entity) {
    std::vector<const Packet*> found;
    for (const auto& m : registry.ctx<Outbox>().messages) {
      if (const auto* p = dynamic_cast<const Packet*>(m.packet.get()); p && m.to == to) found.push_back(p);
    }
    return found;
  }
  const SrvCraftReply* reply() {
    const auto replies = got<SrvCraftReply>();
    return replies.empty() ? nullptr : replies.back();
  }
};
}  // namespace

TEST(Make, AMakingSkillMakesTheItemFromItsMaterials) {
  Maker m(100);
  m.make(4);
  const auto made = at(m.registry, m.me, 12);
  ASSERT_TRUE(made != entt::null);
  EXPECT_EQ(4, m.registry.get<RoseCommon::ItemDef>(made).id);
  const auto& item = m.registry.get<Component::Item>(made);
  EXPECT_EQ(1000, item.life);
  EXPECT_TRUE(item.hasSocket);
  EXPECT_TRUE(item.isAppraised);
  EXPECT_EQ(3u, m.count(72));
  EXPECT_EQ(1u, m.count(73));
  EXPECT_EQ(50, m.magic());
  ASSERT_TRUE(m.reply());
  EXPECT_EQ(Result::SUCCESS, m.reply()->get_result());
  EXPECT_EQ(12, m.reply()->get_stepOrIndex());
  EXPECT_LT(0, m.reply()->get_progress(0));
  EXPECT_LT(0, m.reply()->get_progress(1));
  EXPECT_EQ(4u, m.reply()->get_item().get_header().get_id());
  // Those in view see it start.
  const auto started = m.got<SrvCraftStatus>(Outbox::To::Nearby);
  ASSERT_EQ(1u, started.size());
  EXPECT_EQ(SrvCraftStatus::CRAFT_START, started[0]->get_stats());
}

TEST(Make, AStepThatFallsShortUsesTheMaterialsUpToIt) {
  Maker m(100, {{72, 53, 5}, {73, 187, 2}});  // quality 1 never passes the first step
  m.make(4);
  EXPECT_EQ(3u, m.count(72));
  EXPECT_EQ(2u, m.count(73));
  EXPECT_TRUE(at(m.registry, m.me, 12) == entt::null);
  ASSERT_TRUE(m.reply());
  EXPECT_EQ(Result::FAIL, m.reply()->get_result());
  EXPECT_EQ(0, m.reply()->get_stepOrIndex());
}

TEST(Make, WrongOrShortMaterialsUseNoneOfThem) {
  using Bag = std::vector<std::tuple<size_t, uint16_t, uint32_t>>;
  for (const auto& [bag, result] : std::vector<std::pair<Bag, Result>>{
           {{{72, 52, 5}, {73, 187, 2}}, Result::INVALID_ITEM},
           {{{72, 51, 5}, {73, 51, 2}}, Result::INVALID_ITEM},
           {{{72, 51, 1}, {73, 187, 2}}, Result::MISSING_ITEM},
           {{{72, 51, 5}}, Result::INVALID_ITEM},
       }) {
    Maker m(100, bag);
    m.make(4);
    ASSERT_TRUE(m.reply());
    EXPECT_EQ(result, m.reply()->get_result());
    EXPECT_EQ(0, m.reply()->get_stepOrIndex());
    EXPECT_EQ(std::get<2>(bag[0]), m.count(72));
    EXPECT_EQ(50, m.magic());  // the skill's cost is paid, as the client takes it off when it asks
  }
}

TEST(Make, WithoutMpOrRoomNothingIsMade) {
  Maker poor(10);
  poor.make(4);
  ASSERT_TRUE(poor.reply());
  EXPECT_EQ(Result::INVALID_CONDITION, poor.reply()->get_result());
  EXPECT_EQ(5u, poor.count(72));
  EXPECT_EQ(10, poor.magic());

  Maker full(100);
  for (size_t slot = 12; slot < 42; ++slot) put(full.registry, full.me, slot, full.es->game_data().items.at({3, 9}));
  full.make(4);
  ASSERT_TRUE(full.reply());
  EXPECT_EQ(Result::INVALID_CONDITION, full.reply()->get_result());
  EXPECT_EQ(5u, full.count(72));
  EXPECT_EQ(2u, full.count(73));
}

TEST(Make, ASkillTooLowOrAnotherMakingNumberIsIgnored) {
  Maker m(100);
  m.make(5);
  m.make(9);  // no making number
  Items::make_item(*m.es, m.me, CliCraftReq::create(0, ItemType::ITEM_WEAPON_R, 4, {72, 73, 0, 0}),
                   [](int32_t) { return 1; });  // no skill in the slot
  EXPECT_EQ(nullptr, m.reply());
  EXPECT_EQ(100, m.magic());
}

TEST(Make, HowRefiningEndedIsPassedOnButNotHowMakingDid) {
  Maker m(100, {});
  Items::craft_report(*m.es, m.me, CliCraftStatus::create(CliCraftStatus::UPGRADE_SUCCESS, 8, 4));
  const auto shown = m.got<SrvCraftStatus>(Outbox::To::Nearby);
  ASSERT_EQ(1u, shown.size());
  EXPECT_EQ(SrvCraftStatus::UPGRADE_SUCCESS, shown[0]->get_stats());
  EXPECT_EQ(4, shown[0]->get_id());
  Items::craft_report(*m.es, m.me, CliCraftStatus::create(CliCraftStatus::CRAFT_SUCCESS, 8, 4));
  EXPECT_EQ(1u, m.got<SrvCraftStatus>(Outbox::To::Nearby).size());
}
