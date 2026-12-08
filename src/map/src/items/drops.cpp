#include "items/drops.h"

#include <algorithm>

namespace Items {
namespace {
using RoseCommon::ItemType;

// The world's drop rates in percent (WORLD_VAR_DROP_I, _M), the original's.
constexpr int32_t world_drop = 100;
constexpr int32_t world_drop_money = 100;
constexpr uint32_t most_dropped = 10;  // in one stack
constexpr int32_t max_life = 1000;     // MAX_ITEM_LIFE
constexpr uint8_t rare = 3;            // a rarity type with its own option roll
// Drop table entries: items are above this; 1 to 4 pick one of five further
// entries from 26 + entry * 5.
constexpr int32_t first_item_entry = 1000;
constexpr size_t further_entries = 26;
constexpr int32_t further_picks = 5;

// A number in 0..n-1 (RANDOM(n)).
int32_t below(const Battle::Roll& roll, int32_t n) { return roll(n) - 1; }

// An option of the Taiwan table: 1 to 6 most of the time, up to 80 rarely.
uint16_t taiwan_option(const Battle::Roll& roll) {
  const auto pick = below(roll, 100);
  const auto [from, to] = pick <= 35   ? std::pair{1, 7}
                          : pick <= 70 ? std::pair{7, 49}
                          : pick <= 85 ? std::pair{49, 65}
                          : pick <= 95 ? std::pair{65, 73}
                                       : std::pair{73, 81};
  return static_cast<uint16_t>(from + below(roll, to - from));
}

// The option, durability and life of dropped equipment.
void equipment(Drop& drop, const RoseCommon::ItemDef& def, const Killer& killer, const MonsterDrops& monster,
               const Battle::Roll& roll) {
  const auto level = static_cast<float>(monster.level);
  // In Taiwan only the rare kind keeps its own roll.
  if (def.rarity_type == rare) {
    drop.gem_opt = static_cast<uint16_t>(100 + below(roll, 41));
  } else {
    const auto t = roll(100);
    if (def.type != ItemType::ITEM_RING) {
      const float base = level * 0.4f + static_cast<float>((monster.drop_item - 35) * 4 + 80 - t + killer.charm);
      const auto option = static_cast<int32_t>(base * 24.f / static_cast<float>(t + 13) - 100.f);
      if (option > 0) {
        drop.gem_opt = taiwan_option(roll);
        drop.appraised = true;
      }
    }
  }
  // The 2003 server then gave every piece a socket; the client's copy of
  // the formula does not.
  const auto durability = static_cast<int32_t>(static_cast<float>(def.durability) *
                                               (level * 0.3f + static_cast<float>(monster.drop_item * 2 + 320)) *
                                               0.5f / static_cast<float>(below(roll, 100) + 201));
  drop.durability = static_cast<uint8_t>(std::clamp(durability, 0, 100));
  const auto life = (monster.drop_item + 200) * 80 / (31 + below(roll, 100));
  drop.life = static_cast<uint16_t>(std::clamp(life, 0, max_life));
}
}  // namespace

std::optional<Drop> roll_drop(const Killer& killer, const MonsterDrops& monster, uint16_t map, const GameData& data,
                              const Battle::Roll& roll) {
  const auto diff = std::max(killer.level - monster.level, 0);
  if (diff >= 10) return std::nullopt;
  // The Taiwan formula; for a level gap under 9 it is also the others'.
  const auto chance = static_cast<float>(world_drop + monster.drop_item - roll(100) - 10 + killer.drop_rate);
  const auto var = static_cast<int32_t>(diff < 9 ? (chance - static_cast<float>(diff + 16) * 3.5f) * 0.38f
                                                 : (chance - static_cast<float>(diff + 20) * 5.5f) * 0.23f);
  if (var <= 0) return std::nullopt;

  if (roll(100) <= monster.drop_money) {
    const auto money = (monster.level + 20) * (monster.level + var + 40) * world_drop_money / 3200;
    if (money <= 0) return std::nullopt;
    return Drop{money_type, 0, static_cast<uint32_t>(money)};
  }

  const auto row = static_cast<uint16_t>(monster.drop_item - roll(100) >= 0 ? monster.drop_type : map);
  auto entry = data.drop_entry(row, static_cast<size_t>(below(roll, std::min(var, 30))));
  if (entry <= first_item_entry) {
    if (entry < 1 || entry > 4) return std::nullopt;
    entry = data.drop_entry(row, further_entries + static_cast<size_t>(entry * further_picks + below(roll, further_picks)));
    if (entry <= first_item_entry) return std::nullopt;
  }
  Drop drop{static_cast<uint8_t>(entry / 1000), static_cast<uint16_t>(entry % 1000)};
  // Only what the item tables know.
  const auto* def = data.item(drop.type, drop.id);
  if (!def) return std::nullopt;
  if (drop.type >= ItemType::ITEM_ETC_GEM && drop.type != ItemType::ITEM_RIDING) {
    const auto count = 1 + ((monster.level + 10) / 9 + roll(20) + killer.drop_rate) / (var + 4);
    drop.count = std::min(static_cast<uint32_t>(std::max(count, 1)), most_dropped);
  } else if (drop.type < ItemType::ITEM_CONSUMABLE || drop.type == ItemType::ITEM_RIDING) {
    equipment(drop, *def, killer, monster, roll);
  }
  return drop;
}
}  // namespace Items
