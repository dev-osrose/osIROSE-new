// Copyright 2016 Chirstopher Torres (Raven), L3nn0x
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
// http ://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

/*!
 * \file itemdb.h
 * \brief ItemDef, what an item is: the map server reads them from the
 * converter's srv_data item_db.json (GameData).
 */
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "dataconsts.h"

namespace RoseCommon
{
  // What an item adds to an ability (the client's AT_* numbers) while worn.
  struct ItemBonus {
    uint16_t type = 0;
    int32_t value = 0;
  };

  struct ItemDef {
    ItemType type = ItemType::NONE;
    uint16_t subtype = 0;  // the client's ITEM_TYPE: 211 one-handed sword, 311 potion...
    uint16_t id = 0;
    uint32_t buy_price = 0;
    uint32_t sell_price = 0;  // the price rate, as the old item_db table had it
    uint16_t weight = 0;
    bool is_stackable = false;

    /// Damage
    uint16_t atk = 0;
    uint16_t def = 0;
    uint16_t range = 0;
    uint8_t slots = 0;
    uint8_t level = 0;

    uint16_t attack_speed = 0;
    uint16_t move_speed = 0;
    uint16_t magic = 0;
    uint16_t quality = 0;
    uint16_t resistance = 0;
    uint16_t motion_type = 0;  // which attack motions a weapon plays
    std::vector<ItemBonus> bonuses;
    std::vector<ItemBonus> gem_bonuses;  // what a gem gives the piece it is socketed in
    std::vector<ItemBonus> requirements;  // the abilities (AT_*) wearing it takes, at least each value
    uint16_t equipable_jobs = 0;          // its row of the class table (0: anyone)

    // Consumables: the ability (AT_*) one adds to and how much, or what a
    // potion of state `status_id` gives in all; the ability using one takes;
    // its kind of cooldown (0: none) and how long, in seconds.
    uint16_t add_stat_type = 0;
    int32_t add_stat_value = 0;
    uint16_t status_id = 0;
    uint16_t need_stat_type = 0;
    int32_t need_stat_value = 0;
    uint8_t cooldown_kind = 0;
    uint16_t cooldown_s = 0;

    uint16_t durability = 0;  // the table's (dropped equipment's is rolled from it)
    uint8_t rarity_type = 0;  // 3: a rare option when dropped
    uint8_t usage = 0;        // ITEM_DONT_SELL (0x01) and other limits
    uint16_t crafting_id = 0;  // its product row: what it is made of, and taken apart into
    uint16_t make_number = 0;          // the making skills' power that makes it (0: none)
    uint16_t skill_level = 0;          // the making skill's level it needs
    uint16_t crafting_difficulty = 0;

    // Ride parts: the part slot it goes in (0 body to 4 arms), 21 a cart's
    // or 31 castle gear's, the fuel an engine uses, the health a part gives
    // the cart, and the class row it needs (0: anyone).
    uint8_t part_index = 0;
    uint8_t part_type = 0;
    uint16_t fuel_use = 0;
    uint16_t cart_hp = 0;
    uint16_t required_class = 0;
    uint16_t ability_type = 0;  // an ability part's kind: 1 a second seat

    // Model id
    uint32_t view_id = 0;

    std::string name;
    std::string desc;
  };
}
