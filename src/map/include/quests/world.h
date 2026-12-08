#pragma once

#include "entity.h"

#include <cstdint>

class EntitySystem;

// Triggers the world runs for players: a
// monster's death trigger, which its killer's client is told to run
// (PAKWC_NPC_EVENT) and which runs only right after; a map's join trigger
// (Send_gsv_JOIN_ZONE); its kill and dead triggers when a player kills a
// player with PK on (classUSER::Dead).
namespace QuestWorld {
// Monster `npc_id` died at `killer`'s hand: a player's client is told to run
// its death trigger, if it has one.
void npc_died(EntitySystem&, Entity killer, uint16_t npc_id);
// A player came onto its map: the map's join trigger runs, with no reply.
void joined(EntitySystem&, Entity);
// `killer` (a player or its summon) killed the player `dead`: with PK on, the
// killer runs the map's kill trigger, the dead its dead trigger.
void pk_death(EntitySystem&, Entity killer, Entity dead);
// Its team changed: those around it see it again (but not while joining).
void team_shown_again(EntitySystem&, Entity);
}  // namespace QuestWorld
