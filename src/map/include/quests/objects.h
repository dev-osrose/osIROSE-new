#pragma once

#include "entity.h"

#include "srv_event_add.h"

#include <sqlpp23/mysql/mysql.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <set>

class EntitySystem;

// What quests keep on the townspeople and on the event objects (CObjNPC,
// CObjEVENT): twenty variables each, the first
// their status, shown to those around (SET_EVENT_STATUS). A townsperson's
// are kept by its NPC id, for every one of that id; an event object's on it.
namespace QuestObjects {
inline constexpr size_t var_count = 20;  // MAX_OBJ_VAR_CNT
using Vars = std::array<int16_t, var_count>;

// The townspeople's variables by NPC id, in the registry's context; those
// changed since they were last saved.
struct NpcVars {
  std::map<uint16_t, Vars> by_npc;
  std::set<uint16_t> changed;
};

// Every NPC's saved variables (none changed yet).
NpcVars load(sqlpp::mysql::connection&);
// Saves the changed NPCs' variables in place of what they had; none are
// changed after.
void save(sqlpp::mysql::connection&, NpcVars&);

// Puts saved variables in place: the townspeople show their status.
void restore(Registry&, NpcVars);

// Variable `n` of NPC `npc`: 0 when never set or past the twenty.
int16_t npc_var(const Registry&, uint16_t npc, size_t n);
// Sets it; a new status (variable 0) is shown around each NPC of that id.
void set_npc_var(EntitySystem&, uint16_t npc, size_t n, int16_t value);
// Sets variable `n` of event object `event`; a new status is shown around it.
void set_event_var(EntitySystem&, Entity event, size_t n, int16_t value);

// ADD_EVENTOBJ: an event object as its client sees it.
RoseCommon::Packet::SrvEventAdd appearance(const Registry&, Entity event);

// Reward 012: townsperson `npc` says quest string `string` to those around
// (0), as a shout (1) or to the map (2) (Send_gsv_CHAT, SHOUT,
// ANNOUNCE_CHAT); false for another kind. An unknown string is not said.
bool say(EntitySystem&, Entity npc, uint8_t kind, uint32_t string);

// Reward 034: op 0 hides the NPC, 1 shows it, anything else toggles it
// (SET_NPC_SHOW to those around).
void show_npc(EntitySystem&, Entity npc, uint8_t op);
}  // namespace QuestObjects
