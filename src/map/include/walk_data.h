#pragma once

#include "json.hpp"

#include <cstdint>
#include <filesystem>
#include <map>
#include <utility>
#include <vector>

// Where monsters may walk (walk_data.json: each map block's .MOV file, cells
// of 5 m, 0 walkable and anything else blocked). As the original server
// (CZoneFILE::LoadMOV, IsMovablePOS): a block without data is blocked; a map
// without any is walkable everywhere, so missing data never freezes its
// monsters.
struct WalkData {
  static constexpr float cell = 500.f;     // a cell's side (cm)
  static constexpr float block = 16000.f;  // a map block's side (32 cells)
  static constexpr int32_t blocks = 64;    // map blocks along a map's side

  struct Block {
    size_t width = 0;
    size_t height = 0;
    std::vector<uint8_t> cells;  // rows from the block's top
  };

  std::map<uint16_t, std::map<std::pair<int32_t, int32_t>, Block>> maps;

  // Whether a monster may walk to (x, y) on `map` (cm).
  bool walkable(uint16_t map, float x, float y) const;
};

// walk_data.json's rows; blocks whose cells are not valid base64 are left out.
WalkData walk_from_json(const nlohmann::json& rows);
// `dir`/walk_data.json; empty (everything walkable) without the file.
WalkData load_walk(const std::filesystem::path& dir);
