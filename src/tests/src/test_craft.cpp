#include "gtest/gtest.h"

#include "components/magic.h"
#include "components/npc.h"
#include "components/skills.h"
#include "items/craft.h"
#include "kit/item_kit.h"
#include "srv_craft_enhance_reply.h"
#include "srv_craft_status.h"
#include "srv_equip_item.h"

#include <deque>

// Gems, refining and taking apart (PAKCS_CRAFT_ENHANCE_REQ).

using namespace ItemKit;
using namespace RoseCommon::Packet;
using RoseCommon::ItemType;
using Request = CliCraftEnhanceReq;
using Result = SrvCraftEnhanceReply::CraftEnhancementResult;

namespace {
constexpr float x0 = 520000, y_0 = 520000;
constexpr uint16_t guide = 600;  // an NPC in reach
constexpr uint8_t skill_slot = 4;

// RANDOM(n) rolls of 0 to n - 1, as told; then 0.
Battle::Roll below(std::deque<int32_t> values) {
  auto left = std::make_shared<std::deque<int32_t>>(std::move(values));
  return [left](int32_t n) {
    int32_t value = 0;
    if (!left->empty()) {
      value = left->front();
      left->pop_front();
    }
    return std::min(value, n - 1) + 1;
  };
}

RoseCommon::ItemDef item(ItemType type, uint16_t id, uint16_t subtype, uint16_t quality, uint16_t crafting = 0,
                         uint16_t durability = 0) {
  auto made = def(type, subtype, id);
  made.quality = quality;
  made.crafting_id = crafting;
  made.durability = durability;
  made.is_stackable = type >= ItemType::ITEM_CONSUMABLE && type <= ItemType::ITEM_ETC2;
  return made;
}

std::shared_ptr<GameData> data() {
  auto data = std::make_shared<GameData>();
  for (const auto& made : {
           item(ItemType::ITEM_ARMOR, 2, 121, 40, 51, 50),  // armour, made of row 51
           item(ItemType::ITEM_ARMOR, 4, 121, 40),          // armour made of nothing
           item(ItemType::ITEM_ARMOR, 5, 121, 100),
           item(ItemType::ITEM_ETC_GEM, 301, 411, 30),
           item(ItemType::ITEM_ETC_GEM, 320, 411, 200),
           item(ItemType::ITEM_ETC, 51, 426, 50),
           item(ItemType::ITEM_ETC, 52, 427, 50),
           item(ItemType::ITEM_ETC, 53, 426, 20),
           item(ItemType::ITEM_ETC, 187, 427, 0),
           item(ItemType::ITEM_ETC, 188, 428, 20, 53),
           item(ItemType::ITEM_ETC, 190, 428, 20, 52),
       }) {
    data->items[{static_cast<uint8_t>(made.type), made.id}] = made;
  }
  // Refining armour from grade g: row g + 11. Two of the raw kind 426, one 12:187.
  for (const uint16_t row : {11, 13, 19}) data->products[row] = {426, {{0, 2}, {12187, 1}}};
  data->products[51] = {426, {{0, 12}, {12187, 2}}};
  data->products[52] = {0, {{12187, 5}}};
  data->products[53] = {0, {{12188, 5}}};
  data->skills[900] = {.kind = 2, .power = Items::disassembly_making};
  data->skills[901] = {.kind = 2, .power = Items::refining_making};
  return data;
}

struct Crafter {
  std::unique_ptr<EntitySystem> es = TestKit::entity_system(data());
  Registry& registry = es->registry();
  Entity me = TestKit::character(*es, 501, x0, y_0);

  Crafter() {
    const auto npc = registry.create();
    Component::BasicInfo info{};
    info.id = guide;
    registry.emplace<Component::BasicInfo>(npc, info);
    registry.emplace<Component::Npc>(npc, Component::Npc{1005, 0, 0.f, 0});
    registry.emplace<Component::Position>(npc, x0 + 300, y_0, uint16_t{0}, uint16_t{1}, uint16_t{1});
    registry.get<Component::Magic>(me).mp = 1000;
  }

  Component::Item* give(size_t slot, ItemType type, uint16_t id, uint32_t count = 1) {
    const auto entity = put(registry, me, slot, es->game_data().items.at({static_cast<uint8_t>(type), id}));
    auto& state = registry.get<Component::Item>(entity);
    state.count = count;
    state.durability = 50;
    state.isAppraised = true;
    return &state;
  }
  Component::Item* at_slot(size_t slot) {
    const auto entity = at(registry, me, slot);
    return entity == entt::null ? nullptr : &registry.get<Component::Item>(entity);
  }
  uint32_t held(ItemType type, uint16_t id) {
    uint32_t count = 0;
    for (const auto entity : registry.get<Component::Inventory>(me).items) {
      if (entity == entt::null) continue;
      const auto& made = registry.get<RoseCommon::ItemDef>(entity);
      if (made.type == type && made.id == id) count += registry.get<Component::Item>(entity).count;
    }
    return count;
  }
  int64_t& zuly() { return registry.get<Component::Inventory>(me).zuly; }
  int32_t mp() { return registry.get<Component::Magic>(me).mp; }
  void learn(uint16_t skill) { registry.get<Component::Skills>(me).skills[skill_slot].set_id(skill); }

  void send(Request request, const Battle::Roll& roll = below({})) { Items::craft_enhance(*es, me, request, roll); }
  static Request gem(uint8_t target, uint8_t source) {
    auto request = Request::create(Request::GEM);
    request.set_gem_target(target);
    request.set_gem_source(source);
    return request;
  }
  static Request apart(Request::CraftEnhancementType how, int16_t by, uint8_t target) {
    auto request = Request::create(how);
    request.set_by(by);
    request.set_target(target);
    return request;
  }
  static Request refine(Request::CraftEnhancementType how, int16_t by, uint8_t target,
                        std::array<uint8_t, 3> materials = {72, 73, 0}) {
    auto request = apart(how, by, target);
    request.set_materials(materials);
    return request;
  }

  template <typename Packet>
  std::vector<const Packet*> got(Outbox::To to = Outbox::To::Entity) {
    std::vector<const Packet*> found;
    for (const auto& m : registry.ctx<Outbox>().messages) {
      if (const auto* p = dynamic_cast<const Packet*>(m.packet.get()); p && m.to == to) found.push_back(p);
    }
    return found;
  }
  const SrvCraftEnhanceReply* reply() {
    const auto replies = got<SrvCraftEnhanceReply>();
    return replies.empty() ? nullptr : replies.back();
  }
  std::vector<uint8_t> indices() {
    std::vector<uint8_t> found;
    for (const auto& i : reply()->get_items()) found.push_back(i.get_index());
    return found;
  }
};
}  // namespace

TEST(Gems, AGemGoesIntoAnEmptySocket) {
  Crafter c;
  c.give(3, ItemType::ITEM_ARMOR, 2)->hasSocket = true;
  c.give(80, ItemType::ITEM_ETC_GEM, 301, 2);
  c.send(Crafter::gem(3, 80));
  EXPECT_EQ(301, c.at_slot(3)->gemOpt);
  EXPECT_EQ(1u, c.at_slot(80)->count);
  ASSERT_TRUE(c.reply());
  EXPECT_EQ(Result::GEM_SUCCESS, c.reply()->get_result());
  EXPECT_EQ((std::vector<uint8_t>{3, 80}), c.indices());
  EXPECT_EQ(1u, c.got<SrvEquipItem>(Outbox::To::Nearby).size());  // others see the piece
}

TEST(Gems, TheLastGemLeavesItsSlotEmpty) {
  Crafter c;
  c.give(3, ItemType::ITEM_ARMOR, 2)->hasSocket = true;
  c.give(80, ItemType::ITEM_ETC_GEM, 301);
  c.send(Crafter::gem(3, 80));
  EXPECT_EQ(nullptr, c.at_slot(80));
}

TEST(Gems, NoSocketOrAUsedOneTakesNoGem) {
  Crafter none;
  none.give(3, ItemType::ITEM_ARMOR, 2);
  none.give(80, ItemType::ITEM_ETC_GEM, 301);
  none.send(Crafter::gem(3, 80));
  EXPECT_EQ(Result::GEM_NO_SOCKET, none.reply()->get_result());
  EXPECT_EQ(1u, none.at_slot(80)->count);

  Crafter used;
  auto* piece = used.give(3, ItemType::ITEM_ARMOR, 2);
  piece->hasSocket = true;
  piece->gemOpt = 320;
  used.give(80, ItemType::ITEM_ETC_GEM, 301);
  used.send(Crafter::gem(3, 80));
  EXPECT_EQ(Result::GEM_SOCKET_FULL, used.reply()->get_result());
  EXPECT_EQ(320, used.at_slot(3)->gemOpt);
  EXPECT_EQ(1u, used.at_slot(80)->count);
}

TEST(Gems, OnlyAGemFromTheEtcPagesIntoWornEquipment) {
  Crafter c;
  c.give(3, ItemType::ITEM_ARMOR, 2)->hasSocket = true;
  c.give(20, ItemType::ITEM_ARMOR, 2)->hasSocket = true;  // in the bag
  c.give(50, ItemType::ITEM_ETC_GEM, 301);                // on the consumables page
  c.give(80, ItemType::ITEM_ETC_GEM, 301);
  c.give(81, ItemType::ITEM_ETC, 51);  // no gem
  c.send(Crafter::gem(3, 50));
  c.send(Crafter::gem(20, 80));
  c.send(Crafter::gem(3, 81));
  c.send(Crafter::gem(3, 200));
  EXPECT_EQ(nullptr, c.reply());
  EXPECT_EQ(0, c.at_slot(3)->gemOpt);
}

TEST(Refine, AnNpcRefinesForItsFee) {
  Crafter c;
  c.give(72, ItemType::ITEM_ETC, 51, 5);
  c.give(73, ItemType::ITEM_ETC, 187);
  c.give(12, ItemType::ITEM_ARMOR, 2)->refine = 2;
  c.zuly() = 5000;
  c.send(Crafter::refine(Request::UPGRADE_NPC, guide, 12));
  // Grade 2 of quality 40 against material 50 always takes.
  EXPECT_EQ(3, c.at_slot(12)->refine);
  EXPECT_EQ(5000 - 2880, c.zuly());
  EXPECT_EQ(3u, c.at_slot(72)->count);
  EXPECT_EQ(nullptr, c.at_slot(73));
  ASSERT_TRUE(c.reply());
  EXPECT_EQ(Result::UPGRADE_SUCCESS, c.reply()->get_result());
  EXPECT_EQ((std::vector<uint8_t>{72, 73, 12, 0}), c.indices());
  // The durability change, on an empty item at 0: (200 + 550 + 3 - 640) / 40.
  EXPECT_EQ(2u, c.reply()->get_items()[3].get_item().get_data().get_count());
  // Those in view see it start.
  const auto started = c.got<SrvCraftStatus>(Outbox::To::Nearby);
  ASSERT_EQ(1u, started.size());
  EXPECT_EQ(SrvCraftStatus::UPGRADE_START, started[0]->get_stats());
  EXPECT_EQ(3, started[0]->get_type());
  EXPECT_EQ(2, started[0]->get_id());
}

TEST(Refine, AFailureLosesGrades) {
  Crafter c;
  c.give(72, ItemType::ITEM_ETC, 53, 2);
  c.give(73, ItemType::ITEM_ETC, 187);
  c.give(12, ItemType::ITEM_ARMOR, 5)->refine = 8;
  c.zuly() = 10'000'000;
  c.send(Crafter::refine(Request::UPGRADE_NPC, guide, 12), below({0, 0, 99}));
  // Grade 8 of quality 100 against material 20 never takes; 9 * 18 / 140.
  EXPECT_EQ(7, c.at_slot(12)->refine);
  EXPECT_EQ(Result::UPGRADE_FAIL, c.reply()->get_result());
}

TEST(Refine, ASkillRefinesForMp) {
  Crafter c;
  c.learn(901);
  c.give(72, ItemType::ITEM_ETC, 51, 5);
  c.give(73, ItemType::ITEM_ETC, 187);
  c.give(12, ItemType::ITEM_ARMOR, 2);
  c.zuly() = 0;
  c.send(Crafter::refine(Request::UPGRADE_SKILL, skill_slot, 12));
  EXPECT_EQ(1, c.at_slot(12)->refine);
  EXPECT_EQ(1000 - 216, c.mp());
  // Without the skill: nothing.
  c.learn(900);
  c.send(Crafter::refine(Request::UPGRADE_SKILL, skill_slot, 12));
  EXPECT_EQ(1, c.at_slot(12)->refine);
}

TEST(Refine, WrongOrShortMaterialsUseNothing) {
  const std::vector<std::vector<std::tuple<size_t, uint16_t, uint32_t>>> bags{
      {{72, 52, 5}, {73, 187, 1}},  // another raw kind
      {{72, 51, 1}, {73, 187, 1}},  // too few
      {{72, 51, 5}, {73, 51, 1}},   // not the row's item
  };
  for (const auto& bag : bags) {
    Crafter c;
    for (const auto& [slot, id, count] : bag) c.give(slot, ItemType::ITEM_ETC, id, count);
    c.give(12, ItemType::ITEM_ARMOR, 2)->refine = 2;
    c.zuly() = 5000;
    c.send(Crafter::refine(Request::UPGRADE_NPC, guide, 12));
    ASSERT_TRUE(c.reply());
    EXPECT_EQ(Result::UPGRADE_INVALID_MATERIALS, c.reply()->get_result());
    EXPECT_EQ(5000, c.zuly());
    EXPECT_EQ(std::get<2>(bag[0]), c.at_slot(72)->count);
    EXPECT_EQ(2, c.at_slot(12)->refine);
  }
}

TEST(Refine, NotPastGrade9NotWornNotWithoutTheFee) {
  for (const auto& [slot, grade, money] : std::vector<std::tuple<uint8_t, uint8_t, int64_t>>{
           {12, 9, 1'000'000}, {3, 2, 1'000'000}, {12, 2, 100}}) {
    Crafter c;
    c.give(72, ItemType::ITEM_ETC, 51, 5);
    c.give(73, ItemType::ITEM_ETC, 187);
    c.give(slot, ItemType::ITEM_ARMOR, 2)->refine = grade;
    c.zuly() = money;
    c.send(Crafter::refine(Request::UPGRADE_NPC, guide, slot));
    EXPECT_EQ(5u, c.at_slot(72)->count);
    EXPECT_EQ(money, c.zuly());
    EXPECT_EQ(grade, c.at_slot(slot)->refine);
  }
}

TEST(Apart, AnNpcTakesEquipmentApartForItsFee) {
  Crafter c;
  c.give(12, ItemType::ITEM_ARMOR, 2);
  c.zuly() = 1000;
  c.send(Crafter::apart(Request::DISASSEMBLE_NPC, guide, 12), below({0, 39}));
  EXPECT_EQ(0u, c.held(ItemType::ITEM_ARMOR, 2));
  // 12 of the raw kind's grade for quality 40 (12:51): 12 * 111 * 225 / 60000.
  EXPECT_EQ(4u, c.held(ItemType::ITEM_ETC, 51));
  EXPECT_EQ(1u, c.held(ItemType::ITEM_ETC, 187));  // 2 * 150 * 225 / 60000
  EXPECT_EQ(1000 - 420, c.zuly());
  ASSERT_TRUE(c.reply());
  EXPECT_EQ(Result::DISASSEMBLE_SUCCESS, c.reply()->get_result());
  EXPECT_EQ((std::vector<uint8_t>{72, 73, 12}), c.indices());
}

TEST(Apart, OneOfAStack) {
  Crafter c;
  c.give(72, ItemType::ITEM_ETC, 190, 3);
  c.zuly() = 1000;
  c.send(Crafter::apart(Request::DISASSEMBLE_NPC, guide, 72), below({39}));
  EXPECT_EQ(2u, c.held(ItemType::ITEM_ETC, 190));
  EXPECT_EQ(1u, c.held(ItemType::ITEM_ETC, 187));  // 5 * 150 * 110 / 60000
  EXPECT_EQ(1000 - 220, c.zuly());
}

TEST(Apart, ASocketedGemComesOutFirst) {
  Crafter c;
  auto* piece = c.give(12, ItemType::ITEM_ARMOR, 2);
  piece->hasSocket = true;
  piece->gemOpt = 320;
  c.zuly() = 1000;
  c.send(Crafter::apart(Request::DISASSEMBLE_NPC, guide, 12));
  EXPECT_EQ(0, c.at_slot(12)->gemOpt);  // the piece stays
  EXPECT_EQ(1u, c.held(ItemType::ITEM_ETC_GEM, 320));
  EXPECT_EQ(1000 - 250, c.zuly());
  EXPECT_EQ(Result::DISASSEMBLE_GEM_SUCCESS, c.reply()->get_result());
  EXPECT_EQ((std::vector<uint8_t>{12, 72}), c.indices());  // the piece first
}

TEST(Apart, ASkillTakesApartForMp) {
  Crafter c;
  c.learn(900);
  c.give(12, ItemType::ITEM_ARMOR, 2);
  c.registry.get<Component::Magic>(c.me).mp = 100;
  c.send(Crafter::apart(Request::DISASSEMBLE_SKILL, skill_slot, 12));
  EXPECT_EQ(0u, c.held(ItemType::ITEM_ARMOR, 2));
  EXPECT_EQ(100 - 70, c.mp());
  // Too little MP: nothing.
  c.give(13, ItemType::ITEM_ARMOR, 2);
  c.send(Crafter::apart(Request::DISASSEMBLE_SKILL, skill_slot, 13));
  EXPECT_EQ(1u, c.held(ItemType::ITEM_ARMOR, 2));
}

TEST(Apart, AFullBagTakesNothingApart) {
  Crafter c;
  c.give(12, ItemType::ITEM_ARMOR, 2);
  for (size_t slot = 72; slot < 102; ++slot) c.give(slot, ItemType::ITEM_ETC, 52);
  c.zuly() = 1000;
  c.send(Crafter::apart(Request::DISASSEMBLE_NPC, guide, 12));
  EXPECT_EQ(1u, c.held(ItemType::ITEM_ARMOR, 2));
  EXPECT_EQ(1000, c.zuly());
  EXPECT_EQ(nullptr, c.reply());
}

TEST(Apart, NotWithoutTheFeeAProductOrABagItem) {
  Crafter poor;
  poor.give(12, ItemType::ITEM_ARMOR, 2);
  poor.zuly() = 100;
  poor.send(Crafter::apart(Request::DISASSEMBLE_NPC, guide, 12));
  EXPECT_EQ(1u, poor.held(ItemType::ITEM_ARMOR, 2));
  EXPECT_EQ(100, poor.zuly());

  Crafter c;
  c.zuly() = 1000;
  c.give(12, ItemType::ITEM_ARMOR, 4);  // made of nothing
  c.give(3, ItemType::ITEM_ARMOR, 2);   // worn
  c.send(Crafter::apart(Request::DISASSEMBLE_NPC, guide, 12));
  c.send(Crafter::apart(Request::DISASSEMBLE_NPC, guide, 3));
  c.send(Crafter::apart(Request::DISASSEMBLE_NPC, 999, 12));  // no such NPC
  EXPECT_EQ(1u, c.held(ItemType::ITEM_ARMOR, 4));
  EXPECT_EQ(1u, c.held(ItemType::ITEM_ARMOR, 2));
  EXPECT_EQ(1000, c.zuly());
}

TEST(Apart, AStackThatGivesItsOwnKindKeepsWhatItGives) {
  Crafter c;
  c.give(72, ItemType::ITEM_ETC, 188, 3);
  c.zuly() = 1000;
  c.send(Crafter::apart(Request::DISASSEMBLE_NPC, guide, 72), below({39}));
  EXPECT_EQ(3u, c.held(ItemType::ITEM_ETC, 188));  // one less, one more
}
