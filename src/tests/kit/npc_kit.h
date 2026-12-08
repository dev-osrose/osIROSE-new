#pragma once

#include "entity_system.h"
#include "game_data.h"

#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <random>
#include <string>

// NPC rows (the map server reads monsters' stats from its Lua scripts) for
// tests that spawn monsters.
namespace NpcKit {
// One registerNpc row: `id` with `fields` over zeros (walk speed 200, run
// speed 400, level 1, attack range 100, NPC type 1).
inline std::string row(uint16_t id, const std::map<std::string, int>& fields = {}) {
  std::map<std::string, int> all{{"walk_speed", 200}, {"run_speed", 400}, {"level", 1}, {"attack_range", 100},
                                 {"npc_type", 1}};
  for (const auto* name :
       {"scale", "r_weapon", "l_weapon", "hp", "attack", "hit", "def", "res", "avoid", "attack_spd",
        "is_magic_damage", "ai_type", "give_exp", "drop_type", "drop_money", "drop_item", "union_number",
        "need_summon_count", "sell_tab0", "sell_tab1", "sell_tab2", "sell_tab3", "can_target", "hit_material_type",
        "face_icon", "summon_mob_type", "quest_type", "height"}) {
    all.emplace(name, 0);
  }
  for (const auto& [name, value] : fields) all[name] = value;
  std::string text = "registerNpc(" + std::to_string(id) + ", {\n";
  for (const auto& [name, value] : all) text += "  " + name + " = " + std::to_string(value) + ",\n";
  return text + "})\n";
}

// A world of `data` whose Lua scripts are `rows`.
inline std::unique_ptr<EntitySystem> entity_system(std::shared_ptr<const GameData> data, const std::string& rows) {
  static int made = 0;
  static const auto run = std::random_device{}();  // not getpid(): MSVC has none
  const auto path = std::filesystem::temp_directory_path() /
                    ("npc_kit_" + std::to_string(run) + "_" + std::to_string(++made) + ".lua");
  std::ofstream(path) << rows;
  auto es = std::make_unique<EntitySystem>(1, nullptr, std::move(data), path.string());
  std::filesystem::remove(path);
  return es;
}
}  // namespace NpcKit
