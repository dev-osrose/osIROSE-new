#pragma once

#include "combat/damage.h"
#include "game_data.h"

#include <cstdint>
#include <optional>

// What a killed monster drops (CCal::Get_DropITEM): nothing, money, or an
// item of its own drop row or its map's (drop_db.json), with the count of a
// stack or the option, durability and life of a piece of equipment. The
// client's copy of the formula, with its live Taiwan branches, at the
// original's world drop rates (100 %).
namespace Items {
// Item type of money (ITEM_TYPE_MONEY).
constexpr uint8_t money_type = 31;

// Who made the kill, as far as the drop is concerned.
struct Killer {
  int32_t level = 0;
  int32_t charm = 0;
  int32_t drop_rate = 0;  // GetCur_DropRATE: 0 without what raises it
};

// A monster's row of the NPC table, as far as the drop is concerned.
struct MonsterDrops {
  int32_t level = 0;
  int32_t drop_type = 0;   // its row of the drop table
  int32_t drop_money = 0;  // percent
  int32_t drop_item = 0;
};

// A drop: money (type money_type, count the amount) or an item.
struct Drop {
  uint8_t type = 0;
  uint16_t id = 0;
  uint32_t count = 1;
  uint16_t gem_opt = 0;
  bool appraised = false;
  uint8_t durability = 0;
  uint16_t life = 0;
};

std::optional<Drop> roll_drop(const Killer& killer, const MonsterDrops& monster, uint16_t map, const GameData& data,
                              const Battle::Roll& roll);
}  // namespace Items
