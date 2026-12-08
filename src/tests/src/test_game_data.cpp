#include "gtest/gtest.h"

#include "game_data.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>

// GameData from srv_data JSON. The fixture in data/srv_data copies a few real
// item_db.json entries (and their nulls); a full export is checked when
// ROSE_DATA_DIR points at one.

namespace {
const std::filesystem::path fixture = std::filesystem::path(TEST_DATA_DIR) / "srv_data";

std::filesystem::path temp_dir(const std::string& name) {
  const auto dir = std::filesystem::temp_directory_path() / ("osirose_game_data_" + name);
  std::filesystem::remove_all(dir);
  std::filesystem::create_directories(dir);
  return dir;
}
}  // namespace

TEST(GameData, ReadsAnItemsFields) {
  const auto sword = item_from_json(nlohmann::json::parse(R"({"Id": 1, "Type": 8, "SubType": 211,
      "Name": "Wooden Sword", "Description": "Wood.", "BasePrice": 120, "PriceRate": 10.0, "Weight": 10,
      "Range": 150, "Attack": 7, "Defense": 1, "AttackSpeed": 9, "MovementSpeed": 0, "IsMagic": 0,
      "JemSlots": 1, "FieldModel": 301, "Requirements": [{"Type": 31, "Value": 5}], "Script": "??"})"));
  EXPECT_EQ(RoseCommon::ItemType::ITEM_WEAPON_R, sword.type);
  EXPECT_EQ(211, sword.subtype);
  EXPECT_EQ(1, sword.id);
  EXPECT_EQ(120u, sword.buy_price);
  EXPECT_EQ(10u, sword.sell_price);
  EXPECT_EQ(10, sword.weight);
  EXPECT_EQ(150, sword.range);
  EXPECT_EQ(7, sword.atk);
  EXPECT_EQ(1, sword.def);
  EXPECT_EQ(9, sword.attack_speed);
  EXPECT_EQ(1, sword.slots);
  EXPECT_EQ(5, sword.level);  // the level requirement (AT_LEVEL, 31)
  EXPECT_EQ(301u, sword.view_id);
  EXPECT_EQ("Wooden Sword", sword.name);
  EXPECT_EQ("Wood.", sword.desc);
  EXPECT_FALSE(sword.is_stackable);
}

// What wearing and using items read: requirements, the job set, and a
// consumable's effect, the ability it needs and its cooldown.
TEST(GameData, ReadsWhatUsingItemsNeeds) {
  const auto helmet = item_from_json(nlohmann::json::parse(R"({"Id": 3, "Type": 2, "EquipableJobs": 41,
      "Requirements": [{"Type": 31, "Value": 3}, {"Type": 10, "Value": 20}]})"));
  EXPECT_EQ(41, helmet.equipable_jobs);
  ASSERT_EQ(2u, helmet.requirements.size());
  EXPECT_EQ(10, helmet.requirements[1].type);
  EXPECT_EQ(20, helmet.requirements[1].value);
  const auto potion = item_from_json(nlohmann::json::parse(R"({"Id": 1, "Type": 10, "SubType": 311,
      "StatusId": 62, "AddStatType": 16, "AddStatValue": 300, "NeedStatType": 12, "NeedStatValue": 5,
      "DelayTimeType": 1, "DelayTimeTick": 10})"));
  EXPECT_EQ(62, potion.status_id);
  EXPECT_EQ(16, potion.add_stat_type);
  EXPECT_EQ(300, potion.add_stat_value);
  EXPECT_EQ(12, potion.need_stat_type);
  EXPECT_EQ(5, potion.need_stat_value);
  EXPECT_EQ(1, potion.cooldown_kind);
  EXPECT_EQ(10, potion.cooldown_s);
  const auto rare = item_from_json(nlohmann::json::parse(R"({"Id": 2, "Type": 8, "Durability": 50, "RarityType": 3})"));
  EXPECT_EQ(50, rare.durability);
  EXPECT_EQ(3, rare.rarity_type);
}

// What the battle formulas read: quality, resistance, the motion, and the
// bonuses (AT_* number and value) an item or a socketed gem gives.
TEST(GameData, ReadsWhatTheFormulasNeed) {
  const auto bow = item_from_json(nlohmann::json::parse(R"({"Id": 3, "Type": 8, "SubType": 231,
      "Quality": 31, "Resistances": 4, "MotionType": 6, "Bonuses": [{"Type": 18, "Value": 3}, {"Type": 20, "Value": -2}],
      "GemBonuses": null})"));
  EXPECT_EQ(31, bow.quality);
  EXPECT_EQ(4, bow.resistance);
  EXPECT_EQ(6, bow.motion_type);
  ASSERT_EQ(2u, bow.bonuses.size());
  EXPECT_EQ(18, bow.bonuses[0].type);
  EXPECT_EQ(3, bow.bonuses[0].value);
  EXPECT_EQ(-2, bow.bonuses[1].value);
  EXPECT_TRUE(bow.gem_bonuses.empty());
  const auto gem = item_from_json(nlohmann::json::parse(
      R"({"Id": 301, "Type": 11, "Bonuses": null, "GemBonuses": [{"Type": 11, "Value": 2}]})"));
  EXPECT_TRUE(gem.bonuses.empty());
  ASSERT_EQ(1u, gem.gem_bonuses.size());
  EXPECT_EQ(11, gem.gem_bonuses[0].type);
}

// The converter writes null for missing text and lists; a null once stopped a
// server at start-up.
TEST(GameData, NullsReadAsNothing) {
  const auto blank = item_from_json(nlohmann::json::parse(
      R"({"Id": 0, "Type": 1, "SubType": null, "Name": null, "Description": null, "PriceRate": null,
          "Requirements": null, "Bonuses": null, "Script": null})"));
  EXPECT_EQ(0, blank.subtype);
  EXPECT_EQ("", blank.name);
  EXPECT_EQ("", blank.desc);
  EXPECT_EQ(0, blank.level);
}

TEST(GameData, ConsumablesGemsAndMaterialsStack) {
  for (int type : {10, 11, 12, 13}) {
    EXPECT_TRUE(item_from_json({{"Id", 1}, {"Type", type}}).is_stackable) << type;
  }
  for (int type : {1, 5, 8, 14}) {
    EXPECT_FALSE(item_from_json({{"Id", 1}, {"Type", type}}).is_stackable) << type;
  }
}

TEST(GameData, LoadsTheItemsOfADirectory) {
  const auto data = load_game_data(fixture);
  EXPECT_EQ(4u, data.items.size());  // the five entries but the blank id 0
  ASSERT_NE(nullptr, data.item(5, 1));
  EXPECT_EQ(70, data.item(5, 1)->move_speed);
  EXPECT_EQ(3, data.item(5, 1)->level);
  ASSERT_NE(nullptr, data.item(1, 2));
  EXPECT_EQ("Black Mask", data.item(1, 2)->name);
  EXPECT_EQ(nullptr, data.item(1, 0));
  EXPECT_EQ(nullptr, data.item(8, 999));
  EXPECT_EQ(nullptr, data.item(99, 1));
}

TEST(GameData, LoadsTheRefineGrades) {
  const auto data = load_game_data(fixture);
  EXPECT_EQ(14, data.grade(2).hit);
  EXPECT_EQ(7, data.grade(2).defence);
  EXPECT_EQ(2, data.grade(2).avoid);
  // Unrefined and unknown grades add nothing.
  EXPECT_EQ(0, data.grade(0).hit);
  EXPECT_EQ(0, data.grade(9).defence);
}

TEST(GameData, NoGradeFileMeansNoGrades) {
  const auto dir = temp_dir("no_grades");
  std::ofstream(dir / "item_db.json") << "[]";
  EXPECT_EQ(0, load_game_data(dir).grade(1).hit);
}

TEST(GameData, LoadsHowLongAttackMotionsPlay) {
  const auto data = load_game_data(fixture);
  // Row 8 of the motion types is the attack; its column is the weapon's motion type.
  const auto bare = data.motions.avatar_attack(0, false);
  ASSERT_TRUE(bare);
  EXPECT_EQ(27, bare->frame_count);
  EXPECT_EQ(30, bare->frames_per_second);
  EXPECT_EQ(46, data.motions.avatar_attack(1, true)->frame_count);
  // A motion with no frames, an empty column or an unknown type is none.
  EXPECT_FALSE(data.motions.avatar_attack(0, true));
  EXPECT_FALSE(data.motions.avatar_attack(2, false));
  EXPECT_FALSE(data.motions.avatar_attack(7, false));
  const auto jelly = data.motions.npc_attack(2);
  ASSERT_TRUE(jelly);
  EXPECT_EQ(57, jelly->frame_count);
  EXPECT_FALSE(data.motions.npc_attack(3));
  EXPECT_FALSE(data.motions.npc_attack(99));
}

TEST(GameData, LoadsTheSkillPointsLevelsGive) {
  const auto data = load_game_data(fixture);
  EXPECT_EQ(2u, data.skill_points_for(10));
  // Race 0 starts at STR, DEX, INT, CON 15 and CHARM, SENSE 10.
  EXPECT_EQ((std::array<uint16_t, 6>{15, 15, 15, 15, 10, 10}), data.starting_stats.at(0));
  EXPECT_EQ(0u, data.skill_points_for(11));
  EXPECT_EQ(0u, data.skill_points_for(18));
}

TEST(GameData, LoadsEachMapsPlanet) {
  const auto data = load_game_data(fixture);
  EXPECT_EQ(std::optional<uint8_t>{1}, data.planet(1));
  EXPECT_EQ(std::optional<uint8_t>{2}, data.planet(51));
  EXPECT_FALSE(data.planet(2));
}

TEST(GameData, AMissingFileIsAnErrorNamingIt) {
  const auto dir = temp_dir("missing");
  try {
    load_game_data(dir);
    FAIL() << "loaded a directory without item_db.json";
  } catch (const std::runtime_error& e) {
    EXPECT_NE(std::string::npos, std::string(e.what()).find("item_db.json")) << e.what();
  }
}

TEST(GameData, BrokenJsonIsAnErrorNamingTheFile) {
  const auto dir = temp_dir("broken");
  std::ofstream(dir / "item_db.json") << "[{\"Id\": 1,";
  try {
    load_game_data(dir);
    FAIL() << "loaded broken JSON";
  } catch (const std::runtime_error& e) {
    EXPECT_NE(std::string::npos, std::string(e.what()).find("item_db.json")) << e.what();
  }
}

TEST(GameData, LoadsARealExport) {
  const char* dir = std::getenv("ROSE_DATA_DIR");
  if (!dir) GTEST_SKIP() << "ROSE_DATA_DIR not set";
  const auto data = load_game_data(dir);
  EXPECT_GT(data.items.size(), 3000u);
  ASSERT_NE(nullptr, data.item(8, 1));
  EXPECT_EQ("Wooden Sword", data.item(8, 1)->name);
  EXPECT_EQ(9, data.item(8, 1)->attack_speed);
  EXPECT_EQ(7, data.grade(1).hit);
  // Map 2's day: 160 ticks, day from 11, evening 112, night 128.
  EXPECT_EQ(160u, data.days.at(2).cycle);
  EXPECT_EQ(128u, data.days.at(2).night);
  // Map 1's event object: id 1 in block 31, 32.
  ASSERT_EQ(1u, data.event_objects.at(1).size());
  EXPECT_EQ(1, data.event_objects.at(1)[0].event_id);
  EXPECT_EQ(31, data.event_objects.at(1)[0].block_x);
  EXPECT_EQ(509565.f, data.event_objects.at(1)[0].x);
  // What quests have townspeople say, and who they are.
  EXPECT_EQ(0u, data.quest_strings.at(1).find("Transport to Junon Cartel"));
  EXPECT_FALSE(data.npc_names.empty());
  // Monsters with a death trigger, whose triggers run only after their death.
  ASSERT_FALSE(data.death_triggers.empty());
  const auto& [npc, trigger] = *data.death_triggers.begin();
  const auto at = data.quests.find(std::string_view{trigger});
  ASSERT_TRUE(at);
  EXPECT_TRUE(std::ranges::contains(data.quests.owners(*at), npc));
  EXPECT_TRUE(data.motions.avatar_attack(0, false));
  EXPECT_TRUE(data.motions.npc_attack(2));
  EXPECT_EQ(2u, data.skill_points_for(10));
  // A potion's state, which applies itself at 100 a second.
  ASSERT_NE(nullptr, data.status(62));
  EXPECT_EQ(1, data.status(62)->type);
  EXPECT_EQ(62, data.status(62)->apply.at(0).first);
  EXPECT_EQ(100, data.status(62)->apply.at(0).second);
  EXPECT_EQ(62, data.item(10, 1)->status_id);
  EXPECT_EQ(12041, data.drop_entry(1, 0));  // Values[1]
  // A townsperson's store: its tabs' rows, and what they hold.
  const auto store = data.npc_stores.find(1005);
  ASSERT_NE(data.npc_stores.end(), store);
  EXPECT_EQ((std::array<uint16_t, 4>{217, 218, 219, 0}), store->second.tabs);
  EXPECT_EQ(0, store->second.union_no);
  EXPECT_EQ(10651, data.store_item(217, 0));  // Values[2]
  EXPECT_EQ(0, data.store_item(217, 48));
  EXPECT_EQ(0, data.store_item(1, 0));       // a row of nothing
  EXPECT_EQ(data.npc_stores.end(), data.npc_stores.find(1001));  // no store
  // What armour 3:7 is made of: a raw kind first, then two materials.
  EXPECT_EQ(231, data.item(3, 7)->crafting_id);
  const auto* made_of = data.product(231);
  ASSERT_NE(nullptr, made_of);
  EXPECT_EQ(426, made_of->raw_material);
  EXPECT_EQ((std::vector<std::pair<uint32_t, uint16_t>>{{0, 3}, {12171, 5}, {12091, 5}}), made_of->materials);
  EXPECT_EQ((std::vector<std::pair<uint32_t, uint16_t>>{{12071, 1}}), data.product(1)->materials);
  EXPECT_EQ(nullptr, data.product(0));
  ASSERT_TRUE(data.skills.contains(2321));
  EXPECT_EQ(2, data.skills.at(2321).kind);
  EXPECT_EQ(11, data.skills.at(2321).power);
  EXPECT_EQ(1, data.skills.at(2321).level);
  EXPECT_EQ(17, data.skills.at(2321).costs[0].first);  // MP
  EXPECT_LT(0, data.skills.at(2321).costs[0].second);
  // Item 1:1 is made by making number 19 from level 1.
  EXPECT_EQ(19, data.item(1, 1)->make_number);
  EXPECT_EQ(1, data.item(1, 1)->skill_level);
  EXPECT_EQ(18, data.item(1, 1)->crafting_difficulty);
  // Ride parts: a cart body with its health, an engine and its fuel.
  EXPECT_EQ(0, data.item(14, 1)->part_index);
  EXPECT_EQ(21, data.item(14, 1)->part_type);
  EXPECT_EQ(2500, data.item(14, 1)->cart_hp);
  EXPECT_EQ(1, data.item(14, 101)->part_index);
  EXPECT_EQ(2, data.item(14, 101)->fuel_use);
  EXPECT_FALSE(data.riding_refused.empty());
  EXPECT_FALSE(data.riding_refused.contains(1));
  EXPECT_EQ((GameData::PartyExp{4, 4}), data.party_exp_of(1));  // PartyExpA, PartyExpB
  EXPECT_EQ((GameData::PartyExp{0, 0}), data.party_exp_of(5));
  EXPECT_EQ(5000.f, data.sector_size_of(1));     // 4000, raised to the smallest
  EXPECT_EQ(6000.f, data.sector_size_of(3));
  EXPECT_EQ(5000.f, data.sector_size_of(9999));  // no row
  EXPECT_FALSE(data.skills.contains(1));  // a row of nothing
  EXPECT_EQ(0, data.drop_entry(1, 500));
  EXPECT_EQ(0, data.drop_entry(9999, 0));
  EXPECT_TRUE(data.class_includes(1, 111));
  EXPECT_FALSE(data.class_includes(1, 211));
}
