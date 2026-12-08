#include "game_data.h"

#include <algorithm>
#include <array>
#include <fstream>
#include <stdexcept>
#include <string>
#include <string_view>

namespace {
// npc_motions.json's animation types, in the order NPC motions are numbered.
constexpr std::array<std::string_view, 10> npc_motion_kinds{"Stop", "Move",  "Attack",       "Hit",   "Die",
                                                            "Rie",  "Cast1", "SkillAction1", "Cast2", "SkillAction2"};
// The converter writes null for what an entry lacks, and some numbers as floats.
int number(const nlohmann::json& entry, const char* key) {
  const auto it = entry.find(key);
  return it != entry.end() && it->is_number() ? static_cast<int>(it->get<double>()) : 0;
}

std::string text(const nlohmann::json& entry, const char* key) {
  const auto it = entry.find(key);
  return it != entry.end() && it->is_string() ? it->get<std::string>() : std::string{};
}

// The level an item needs: its AT_LEVEL (31) requirement.
int required_level(const nlohmann::json& entry) {
  const auto it = entry.find("Requirements");
  if (it == entry.end() || !it->is_array()) return 0;
  for (const auto& requirement : *it) {
    if (number(requirement, "Type") == 31) return number(requirement, "Value");
  }
  return 0;
}

// A list of {"Type", "Value"} bonuses; null reads as none.
std::vector<RoseCommon::ItemBonus> bonuses(const nlohmann::json& entry, const char* key) {
  std::vector<RoseCommon::ItemBonus> list;
  const auto it = entry.find(key);
  if (it == entry.end() || !it->is_array()) return list;
  for (const auto& bonus : *it) {
    list.push_back({static_cast<uint16_t>(number(bonus, "Type")), number(bonus, "Value")});
  }
  return list;
}

GameData::Timing timing(const nlohmann::json& motion) {
  if (!motion.is_object()) return {};
  const auto value = [&motion](const char* key) {
    const auto it = motion.find(key);
    return it != motion.end() && it->is_number() ? it->get<double>() : 0.0;
  };
  return {value("FrameCount"), value("FramesPerSecond")};
}

std::optional<GameData::Timing> with_frames(const GameData::Timing& timing) {
  if (timing.frame_count <= 0) return std::nullopt;
  return timing;
}

nlohmann::json read_json(const std::filesystem::path& path) {
  std::ifstream file(path);
  if (!file) throw std::runtime_error("cannot read " + path.string());
  try {
    return nlohmann::json::parse(file);
  } catch (const nlohmann::json::exception& e) {
    throw std::runtime_error(path.string() + ": " + e.what());
  }
}
}  // namespace

const RoseCommon::ItemDef* GameData::item(uint8_t type, uint16_t id) const {
  const auto it = items.find({type, id});
  return it == items.end() ? nullptr : &it->second;
}

GameData::Grade GameData::grade(uint8_t refine) const {
  const auto it = grades.find(refine);
  return it == grades.end() ? Grade{} : it->second;
}

std::optional<GameData::Timing> GameData::Motions::avatar_attack(uint16_t motion_type, bool female) const {
  if (attack_action >= types.size() || motion_type >= types[attack_action].size()) return std::nullopt;
  const auto it = avatar.find(types[attack_action][motion_type]);
  if (it == avatar.end()) return std::nullopt;
  return with_frames(female ? it->second.second : it->second.first);
}

std::optional<GameData::Timing> GameData::Motions::npc_motion(uint16_t npc_id, int8_t motion) const {
  if (motion < 0) return std::nullopt;
  const auto it = npc.find({npc_id, static_cast<uint8_t>(motion)});
  if (it == npc.end()) return std::nullopt;
  return with_frames(it->second);
}

std::optional<GameData::Timing> GameData::Motions::npc_attack(uint16_t npc_id) const {
  const auto it = npc_attacks.find(npc_id);
  if (it == npc_attacks.end()) return std::nullopt;
  return with_frames(it->second);
}

std::optional<GameData::Timing> GameData::Motions::avatar_motion(uint16_t action, uint16_t motion_type,
                                                                  bool female) const {
  if (action >= types.size()) return std::nullopt;
  const auto& row = types[action];
  uint16_t id = motion_type < row.size() ? row[motion_type] : 0;
  if (id == 0) {
    const auto first = std::ranges::find_if(row, [](uint16_t m) { return m != 0; });
    if (first == row.end()) return std::nullopt;
    id = *first;
  }
  const auto it = avatar.find(id);
  if (it == avatar.end()) return std::nullopt;
  return with_frames(female ? it->second.second : it->second.first);
}

std::optional<uint32_t> GameData::Timing::length_ms(int32_t speed) const {
  const double rate = static_cast<double>(std::max(speed, 1)) / 100.0 * frames_per_second;
  if (frame_count <= 0 || rate <= 0) return std::nullopt;
  return static_cast<uint32_t>(1000.0 * frame_count / rate);
}

float GameData::sector_size_of(uint16_t map) const {
  constexpr float smallest = 5000.f, largest = 12000.f;
  const auto at = sector_sizes.find(map);
  return std::clamp(at == sector_sizes.end() ? smallest : at->second, smallest, largest);
}

GameData::PartyExp GameData::party_exp_of(uint16_t map) const {
  const auto at = party_exp.find(map);
  return at == party_exp.end() ? PartyExp{} : at->second;
}

const GameData::Skill* GameData::skill(uint16_t id) const {
  const auto it = skills.find(id);
  return it == skills.end() ? nullptr : &it->second;
}

uint32_t GameData::skill_points_for(uint16_t level) const {
  const auto it = skill_points.find(level);
  return it == skill_points.end() ? 0 : it->second;
}

int32_t GameData::drop_entry(uint16_t row, size_t n) const {
  const auto it = drops.find(row);
  return it == drops.end() || 1 + n >= it->second.size() ? 0 : it->second[1 + n];
}

const GameData::Product* GameData::product(uint16_t row) const {
  const auto it = row ? products.find(row) : products.end();
  return it == products.end() ? nullptr : &it->second;
}

int32_t GameData::store_item(uint16_t row, size_t column) const {
  const auto it = stores.find(row);
  if (it == stores.end() || 2 + column >= it->second.size()) return 0;
  const auto code = it->second[2 + column];
  return code > 1000 ? code : 0;
}

const GameData::Status* GameData::status(uint16_t id) const {
  const auto it = statuses.find(id);
  return it == statuses.end() ? nullptr : &it->second;
}

bool GameData::class_includes(uint16_t row, uint16_t job) const {
  const auto it = classes.find(row);
  if (it == classes.end()) return false;
  // Values: a first column, then the jobs, ending at a 0; a first job of 0
  // is anyone.
  const auto& values = it->second;
  if (values.size() < 2 || values[1] == 0) return true;
  for (size_t i = 1; i < values.size() && values[i] != 0; ++i) {
    if (values[i] == job) return true;
  }
  return false;
}

std::optional<uint8_t> GameData::planet(uint16_t map) const {
  const auto it = planets.find(map);
  if (it == planets.end()) return std::nullopt;
  return it->second;
}

RoseCommon::ItemDef item_from_json(const nlohmann::json& entry) {
  using RoseCommon::ItemType;
  RoseCommon::ItemDef item;
  item.type = static_cast<ItemType>(number(entry, "Type"));
  item.subtype = static_cast<uint16_t>(number(entry, "SubType"));
  item.id = static_cast<uint16_t>(number(entry, "Id"));
  item.buy_price = static_cast<uint32_t>(number(entry, "BasePrice"));
  item.sell_price = static_cast<uint32_t>(number(entry, "PriceRate"));
  item.weight = static_cast<uint16_t>(number(entry, "Weight"));
  item.is_stackable = item.type == ItemType::ITEM_CONSUMABLE || item.type == ItemType::ITEM_ETC_GEM ||
                      item.type == ItemType::ITEM_ETC || item.type == ItemType::ITEM_ETC2;
  item.atk = static_cast<uint16_t>(number(entry, "Attack"));
  item.def = static_cast<uint16_t>(number(entry, "Defense"));
  item.range = static_cast<uint16_t>(number(entry, "Range"));
  item.slots = static_cast<uint8_t>(number(entry, "JemSlots"));
  item.level = static_cast<uint8_t>(required_level(entry));
  item.attack_speed = static_cast<uint16_t>(number(entry, "AttackSpeed"));
  item.move_speed = static_cast<uint16_t>(number(entry, "MovementSpeed"));
  item.magic = static_cast<uint16_t>(number(entry, "IsMagic"));
  item.quality = static_cast<uint16_t>(number(entry, "Quality"));
  item.resistance = static_cast<uint16_t>(number(entry, "Resistances"));
  item.motion_type = static_cast<uint16_t>(number(entry, "MotionType"));
  item.bonuses = bonuses(entry, "Bonuses");
  item.gem_bonuses = bonuses(entry, "GemBonuses");
  item.requirements = bonuses(entry, "Requirements");
  item.equipable_jobs = static_cast<uint16_t>(number(entry, "EquipableJobs"));
  item.add_stat_type = static_cast<uint16_t>(number(entry, "AddStatType"));
  item.add_stat_value = number(entry, "AddStatValue");
  item.status_id = static_cast<uint16_t>(number(entry, "StatusId"));
  item.need_stat_type = static_cast<uint16_t>(number(entry, "NeedStatType"));
  item.need_stat_value = number(entry, "NeedStatValue");
  item.cooldown_kind = static_cast<uint8_t>(number(entry, "DelayTimeType"));
  item.cooldown_s = static_cast<uint16_t>(number(entry, "DelayTimeTick"));
  item.durability = static_cast<uint16_t>(number(entry, "Durability"));
  item.rarity_type = static_cast<uint8_t>(number(entry, "RarityType"));
  item.usage = static_cast<uint8_t>(number(entry, "Usage"));
  item.crafting_id = static_cast<uint16_t>(number(entry, "CraftingId"));
  item.make_number = static_cast<uint16_t>(number(entry, "MakeNumber"));
  item.skill_level = static_cast<uint16_t>(number(entry, "SkillLevel"));
  item.crafting_difficulty = static_cast<uint16_t>(number(entry, "CraftingDifficulty"));
  item.part_index = static_cast<uint8_t>(number(entry, "PartIndex"));
  item.part_type = static_cast<uint8_t>(number(entry, "PartType"));
  item.fuel_use = static_cast<uint16_t>(number(entry, "FuelUse"));
  item.cart_hp = static_cast<uint16_t>(number(entry, "CartHp"));
  item.required_class = static_cast<uint16_t>(number(entry, "RequiredClass"));
  item.ability_type = static_cast<uint16_t>(number(entry, "AbilityType"));
  item.view_id = static_cast<uint32_t>(number(entry, "FieldModel"));
  item.name = text(entry, "Name");
  item.desc = text(entry, "Description");
  return item;
}

namespace {
constexpr size_t product_materials = 4;

// A list file that may be missing: an empty list then.
nlohmann::json read_optional(const std::filesystem::path& path) {
  return std::filesystem::exists(path) ? read_json(path) : nlohmann::json::array();
}

void load_motions(const std::filesystem::path& dir, GameData::Motions& motions) {
  for (const auto& row : read_optional(dir / "motion_ref.json")) {
    motions.avatar[static_cast<uint16_t>(number(row, "Id"))] = {timing(row.value("Male", nlohmann::json{})),
                                                                timing(row.value("Female", nlohmann::json{}))};
  }
  for (const auto& row : read_optional(dir / "motion_types.json")) {
    const auto id = static_cast<size_t>(number(row, "Id"));
    if (motions.types.size() <= id) motions.types.resize(id + 1);
    const auto list = row.find("Motions");
    if (list == row.end() || !list->is_array()) continue;
    for (const auto& motion : *list) motions.types[id].push_back(motion.is_number() ? motion.get<uint16_t>() : 0);
  }
  for (const auto& npc : read_optional(dir / "npc_motions.json")) {
    const auto list = npc.find("Animations");
    if (list == npc.end() || !list->is_array()) continue;
    const auto id = static_cast<uint16_t>(number(npc, "Id"));
    for (const auto& animation : *list) {
      const auto motion = timing(animation.value("Motion", nlohmann::json{}));
      const auto kind = std::ranges::find(npc_motion_kinds, text(animation, "Type"));
      if (kind != npc_motion_kinds.end()) {
        motions.npc[{id, static_cast<uint8_t>(kind - npc_motion_kinds.begin())}] = motion;
      }
      if (text(animation, "Type") == "Attack") motions.npc_attacks[id] = motion;
    }
  }
}
}  // namespace

GameData load_game_data(const std::filesystem::path& dir) {
  GameData data;
  const auto path = dir / "item_db.json";
  for (const auto& entry : read_json(path)) {
    auto item = item_from_json(entry);
    if (item.id == 0) continue;  // each type's blank first row
    data.items[{static_cast<uint8_t>(item.type), item.id}] = std::move(item);
  }
  load_motions(dir, data.motions);
  data.ai = Ai::load_scripts(dir);
  data.walk = load_walk(dir);
  data.quests = QuestData::load(dir);
  for (const auto& row : read_optional(dir / "zone_data.json")) {
    data.planets[static_cast<uint16_t>(number(row, "Id"))] = static_cast<uint8_t>(number(row, "Planet"));
    data.pvp[static_cast<uint16_t>(number(row, "Id"))] = static_cast<uint8_t>(number(row, "PvpState"));
    const auto tick = [&row](const char* key) { return static_cast<uint32_t>(std::max<int64_t>(number(row, key), 0)); };
    data.days[static_cast<uint16_t>(number(row, "Id"))] = {tick("DayCycle"), tick("MorningTime"), tick("DayTime"),
                                                          tick("EveningTime"), tick("NightTime")};
    // The maps' join, kill and dead triggers, which only the server runs.
    const auto name = [&row](const char* key) {
      const auto at = row.find(key);
      return at != row.end() && at->is_string() ? at->get<std::string>() : std::string{};
    };
    const auto& triggers = data.zone_triggers[static_cast<uint16_t>(number(row, "Id"))] = {
        name("JoinTrigger"), name("KillTrigger"), name("DeadTrigger")};
    for (const auto* trigger : {&triggers.join, &triggers.kill, &triggers.dead}) data.quests.add_server_only(*trigger);
    for (const auto& event : row.value("EventObjects", nlohmann::json::array())) {
      const auto& at = event.value("Position", nlohmann::json::object());
      data.event_objects[static_cast<uint16_t>(number(row, "Id"))].push_back(
          {static_cast<uint16_t>(number(event, "EventId")), static_cast<int8_t>(number(event, "BlockX")),
           static_cast<int8_t>(number(event, "BlockY")), at.value("X", 0.f), at.value("Y", 0.f)});
    }
    data.party_exp[static_cast<uint16_t>(number(row, "Id"))] = {static_cast<int>(number(row, "PartyExpA")),
                                                                static_cast<int>(number(row, "PartyExpB"))};
    data.sector_sizes[static_cast<uint16_t>(number(row, "Id"))] = static_cast<float>(number(row, "SectorSize"));
    if (const auto refused = number(row, "RidingRefused")) {
      data.riding_refused[static_cast<uint16_t>(number(row, "Id"))] = static_cast<uint8_t>(refused);
    }
  }
  for (const auto& row : read_optional(dir / "status_db.json")) {
    auto& status = data.statuses[static_cast<uint16_t>(number(row, "Id"))];
    status.type = static_cast<uint16_t>(number(row, "Type"));
    status.can_duplicate = row.value("CanDuplicate", false);
    status.kind = static_cast<uint8_t>(number(row, "Kind"));
    for (const auto& part : row.value("Apply", nlohmann::json::array())) {
      status.apply.emplace_back(static_cast<uint16_t>(number(part, "Status")), number(part, "Value"));
    }
  }
  for (const auto& row : read_optional(dir / "drop_db.json")) {
    auto& values = data.drops[static_cast<uint16_t>(number(row, "Id"))];
    for (const auto& value : row.value("Values", nlohmann::json::array())) values.push_back(value.get<int32_t>());
  }
  for (const auto& row : read_optional(dir / "product_db.json")) {
    const auto values = row.value("Values", std::vector<int32_t>{});
    const auto at = [&values](size_t c) { return c < values.size() ? std::max(values[c], 0) : 0; };
    GameData::Product product{static_cast<uint16_t>(at(1)), {}};
    // Up to four materials, the first always; after it, the listed ones.
    for (size_t n = 0; n < product_materials && (n == 0 || at(2 + 2 * n) != 0); ++n) {
      product.materials.emplace_back(static_cast<uint32_t>(at(2 + 2 * n)), static_cast<uint16_t>(at(3 + 2 * n)));
    }
    data.products[static_cast<uint16_t>(number(row, "Id"))] = std::move(product);
  }
  for (const auto& row : read_optional(dir / "skill_table.json")) {
    const auto id = static_cast<uint16_t>(number(row, "Id"));
    const auto skill = SkillRow::of(row.value("Values", std::vector<int32_t>{}));
    if (id != 0 && skill) data.skills[id] = *skill;
  }
  for (const auto& row : read_optional(dir / "store_db.json")) {
    auto& values = data.stores[static_cast<uint16_t>(number(row, "Id"))];
    for (const auto& value : row.value("Values", nlohmann::json::array())) values.push_back(value.get<int32_t>());
  }
  for (const auto& row : read_optional(dir / "quest_strings.json")) {
    data.quest_strings[static_cast<uint32_t>(number(row, "Id"))] = row.value("Text", std::string{});
  }
  for (const auto& row : read_optional(dir / "npc_db.json")) {
    if (const auto at = row.find("Name"); at != row.end() && at->is_string()) {
      data.npc_names[static_cast<uint16_t>(number(row, "Id"))] = at->get<std::string>();
    }
    if (const auto at = row.find("DeathTrigger"); at != row.end() && at->is_string() && !at->get<std::string>().empty()) {
      data.death_triggers[static_cast<uint16_t>(number(row, "Id"))] = at->get<std::string>();
    }
    const std::array<uint16_t, 4> tabs{static_cast<uint16_t>(number(row, "SellTab0")),
                                       static_cast<uint16_t>(number(row, "SellTab1")),
                                       static_cast<uint16_t>(number(row, "SellTab2")),
                                       static_cast<uint16_t>(number(row, "SellTab3"))};
    if (tabs == std::array<uint16_t, 4>{}) continue;
    // For a townsperson the drop column is the union it sells to (NPC_UNION_NO).
    data.npc_stores[static_cast<uint16_t>(number(row, "Id"))] = {tabs, static_cast<uint16_t>(number(row, "DropItem"))};
  }
  data.quests.mark_owners(data.death_triggers);
  for (const auto& row : read_optional(dir / "class_db.json")) {
    auto& jobs = data.classes[static_cast<uint16_t>(number(row, "Id"))];
    for (const auto& value : row.value("Values", nlohmann::json::array())) jobs.push_back(value.get<int32_t>());
  }
  for (const auto& row : read_optional(dir / "init_avatar.json")) {
    const auto values = row.value("Values", std::vector<int64_t>{});
    if (values.size() < 6) continue;
    auto& stats = data.starting_stats[static_cast<uint8_t>(number(row, "Id"))];
    for (size_t i = 0; i < stats.size(); ++i) {
      stats[i] = static_cast<uint16_t>(std::clamp<int64_t>(values[i], 0, UINT16_MAX));
    }
  }
  for (const auto& row : read_optional(dir / "skill_points.json")) {
    data.skill_points[static_cast<uint16_t>(number(row, "Level"))] = static_cast<uint32_t>(number(row, "Points"));
  }
  if (const auto grades = dir / "grade_db.json"; std::filesystem::exists(grades)) {
    for (const auto& row : read_json(grades)) {
      data.grades[static_cast<uint8_t>(number(row, "Id"))] = {number(row, "Attack"), number(row, "Hit"),
                                                             number(row, "Defense"), number(row, "Resistance"),
                                                             number(row, "Avoid")};
    }
  }
  return data;
}
