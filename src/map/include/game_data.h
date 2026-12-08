#pragma once

#include "skills/skill_row.h"
#include "ai_data.h"
#include "walk_data.h"
#include "quests/quest_db.h"
#include "itemdb.h"
#include "json.hpp"

#include <array>
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <utility>
#include <vector>

// The static game data the converter (rose_data_converter) exports from the
// client's files to srv_data/*.json. Loaded once at start-up, shared read-only
// by every map; each map's registry holds it in its context.
struct GameData {
  // What a refine grade adds (grade_db.json): attack and hit to a weapon,
  // defence and resistance to what defends.
  struct Grade {
    int32_t attack = 0;
    int32_t hit = 0;
    int32_t defence = 0;
    int32_t resistance = 0;
    int32_t avoid = 0;
  };

  // How long a motion plays at its own speed.
  struct Timing {
    double frame_count = 0;
    double frames_per_second = 0;
    // How long it plays at `speed` percent; none without frames.
    std::optional<uint32_t> length_ms(int32_t speed) const;
  };

  // The attack motions (motion_ref.json, motion_types.json and
  // npc_motions.json): a swing lasts as long as its motion plays.
  struct Motions {
    // The row of motion_types.json that is a normal attack (AVT_ANI_ATTACK).
    static constexpr size_t attack_action = 8;

    std::map<uint16_t, std::pair<Timing, Timing>> avatar;  // male, female
    std::vector<std::vector<uint16_t>> types;  // by action, then by weapon motion type
    std::map<uint16_t, Timing> npc_attacks;    // by NPC id
    // Every NPC motion, by NPC id and its place in npc_motions.json's list
    // (stop 0, move 1, attack 2, hit 3, die 4, run 5, cast 1 6, skill
    // action 1 7, cast 2 8, skill action 2 9).
    std::map<std::pair<uint16_t, uint8_t>, Timing> npc;

    // None when the data has no such motion, or one without frames.
    std::optional<Timing> avatar_attack(uint16_t motion_type, bool female) const;
    // Action `action`'s motion for weapon motion type `motion_type`, or the
    // first that action has.
    std::optional<Timing> avatar_motion(uint16_t action, uint16_t motion_type, bool female) const;
    std::optional<Timing> npc_attack(uint16_t npc_id) const;
    // NPC `npc_id`'s motion `motion`; none for one it does not have.
    std::optional<Timing> npc_motion(uint16_t npc_id, int8_t motion) const;
  };

  std::map<std::pair<uint8_t, uint16_t>, RoseCommon::ItemDef> items;
  std::map<uint8_t, Grade> grades;
  std::map<uint16_t, uint32_t> skill_points;  // by the level that gives them (skill_points.json)
  std::map<uint16_t, uint8_t> planets;        // each map's planet (zone_data.json)
  // Each race's STR, DEX, INT, CON, CHARM and SENSE at the start (init_avatar.json).
  std::map<uint8_t, std::array<uint16_t, 6>> starting_stats;
  // A map's day (zone_data.json): its length in world ticks (0: none) and
  // when morning, day, evening and night start.
  struct Day {
    uint32_t cycle = 0;
    uint32_t morning = 0;
    uint32_t day = 0;
    uint32_t evening = 0;
    uint32_t night = 0;
  };
  std::map<uint16_t, Day> days;
  // A map's triggers (zone_data.json): on joining it, and for the killer and
  // the dead when a player kills a player there.
  struct ZoneTriggers {
    std::string join;
    std::string kill;
    std::string dead;
  };
  std::map<uint16_t, ZoneTriggers> zone_triggers;
  std::map<uint16_t, std::string> death_triggers;  // a monster's death trigger, by NPC id (npc_db.json)
  std::map<uint16_t, std::string> npc_names;       // by NPC id (npc_db.json)
  std::map<uint32_t, std::string> quest_strings;   // what quests have townspeople say (quest_strings.json)
  // An event object of a map (zone_data.json EventObjects): its id in its map
  // block, the block, and where it stands.
  struct EventObject {
    uint16_t event_id = 0;
    int8_t block_x = 0;
    int8_t block_y = 0;
    float x = 0;
    float y = 0;
  };
  std::map<uint16_t, std::vector<EventObject>> event_objects;  // by map  // a monster's death trigger, by NPC id (npc_db.json)
  std::map<uint16_t, uint8_t> pvp;            // each map's PvpState (zone_data.json)
  // A map's party exp factors (PartyExpA, PartyExpB): a party's own exp
  // for a kill grows by (d + A)(d + A + 1) B / 10 + 2.
  struct PartyExp {
    int a = 0;
    int b = 0;
    bool operator==(const PartyExp&) const = default;
  };
  std::map<uint16_t, PartyExp> party_exp;
  // A map's sector size (SectorSize), 5000 to 12000 (MIN_SECTOR_SIZE,
  // MAX_SECTOR_SIZE): how far a shout carries.
  std::map<uint16_t, float> sector_sizes;
  float sector_size_of(uint16_t map) const;
  PartyExp party_exp_of(uint16_t map) const;
  std::map<uint16_t, uint8_t> riding_refused; // the maps that refuse carts (1), castle gear (2) or both
  std::map<uint16_t, std::vector<int32_t>> classes;  // the class table (class_db.json): job sets
  // A state (status_db.json): its kind (1 HP over time, 2 MP over time...),
  // whether another of its kind may replace it, and the states it applies
  // with their values (for a potion, what it gives a second), and whether it
  // is good or bad.
  struct Status {
    uint16_t type = 0;
    bool can_duplicate = false;
    std::vector<std::pair<uint16_t, int32_t>> apply;
    uint8_t kind = 0;  // 0 good, 1 bad, 2 neither
  };
  std::map<uint16_t, Status> statuses;
  std::map<uint16_t, std::vector<int32_t>> drops;  // the drop table (drop_db.json), by row
  // A townsperson's store: the store rows of its four tabs (0 none), and the
  // union it sells to (0 everyone).
  struct NpcStore {
    std::array<uint16_t, 4> tabs{};
    uint16_t union_no = 0;
  };
  std::map<uint16_t, NpcStore> npc_stores;           // by NPC id (npc_db.json)
  std::map<uint16_t, std::vector<int32_t>> stores;  // the store lists (store_db.json), by row
  // A product row (product_db.json): a raw material kind for the first
  // material (0: the first is an item), and up to four materials as
  // item (type * 1000 + id) and count.
  struct Product {
    uint16_t raw_material = 0;
    std::vector<std::pair<uint32_t, uint16_t>> materials;
  };
  std::map<uint16_t, Product> products;
  using Skill = SkillRow;
  std::map<uint16_t, Skill> skills;  // skill_table.json, by row
  // A skill row; nullptr when there is none.
  const Skill* skill(uint16_t id) const;
  Motions motions;
  Ai::Scripts ai;  // the monsters' AI scripts (ai_db.json), by id
  WalkData walk;   // where monsters may walk (walk_data.json)
  QuestData::Db quests;  // the quest triggers (quest_db.json) and time limits

  // nullptr when there is no such item.
  const RoseCommon::ItemDef* item(uint8_t type, uint16_t id) const;
  // Nothing for an unknown grade.
  Grade grade(uint8_t refine) const;
  // Skill points reaching `level` gives; most levels give none.
  uint32_t skill_points_for(uint16_t level) const;
  // Map `map`'s planet (ZONE_PLANET_NO), if the data has the map.
  std::optional<uint8_t> planet(uint16_t map) const;
  // Whether the class table's `row` includes `job` (Check_JobCollection); a
  // row that does not exist includes none.
  bool class_includes(uint16_t row, uint16_t job) const;
  const Status* status(uint16_t id) const;
  // Entry `n` of drop row `row` (DROPITEM_ITEMNO, Values[1 + n]): an item as
  // type * 1000 + id, or 1 to 4 to pick from further entries; 0 for none.
  int32_t drop_entry(uint16_t row, size_t n) const;
  // Column `column` of store list `row` (STORE_ITEM, Values[2 + column]):
  // an item as type * 1000 + id, 0 for none.
  int32_t store_item(uint16_t row, size_t column) const;
  const Product* product(uint16_t row) const;  // none for row 0
};

// One entry of item_db.json. Missing and null fields read as 0 or "".
RoseCommon::ItemDef item_from_json(const nlohmann::json& entry);

// Reads `dir`/item_db.json, and the grade and motion files when they are there. Throws std::runtime_error naming the file when
// it is missing or not valid JSON.
GameData load_game_data(const std::filesystem::path& dir);
