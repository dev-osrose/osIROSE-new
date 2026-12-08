#pragma once

#include "components/hotbar.h"
#include "entity.h"

#include "cli_hotbar_set_icon_req.h"

#include <sqlpp23/mysql/mysql.h>

#include <cstdint>
#include <vector>

class EntitySystem;

// The hotbar: 32 slots, each empty or an icon (an item, command, skill,
// emote, dialog or clan skill), kept with the character.
namespace Hotbars {
using Icons = decltype(Component::Hotbar::items);

// PAKCS_HOTBAR_SET_ICON_REQ: an icon on a slot, or (an empty one) off it;
// answered with the same slot and icon. A slot or kind the client does not
// have is refused.
void set_icon(EntitySystem&, Entity, const RoseCommon::Packet::CliHotbarSetIconReq&);

// Skill slots emptied (a skill forgotten, skills reset): their skill icons
// go, each answered as one the client took off (else the next skill learned
// into the slot would take their place).
void skill_slots_freed(Registry&, Entity, const std::vector<uint16_t>& slots);

// The `hotbar` table: a row per slot with an icon.
Icons load(sqlpp::mysql::connection&, uint32_t character);
void save(sqlpp::mysql::connection&, uint32_t character, const Icons&);
}  // namespace Hotbars
