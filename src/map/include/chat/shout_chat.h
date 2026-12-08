#pragma once

#include "cli_shout_chat.h"
#include "entity.h"
#include "srv_announce_chat.h"

#include <vector>

class EntitySystem;

namespace Chat {
// Sectors of the map around the shouter's a shout reaches, each way (SHOUT_SECTOR).
constexpr long shout_sectors = 3;

// The players a shout from `entity` reaches (CZoneTHREAD::SendShout), itself too.
std::vector<Entity> shout_range(EntitySystem&, Entity);

// PAKCS_SHOUT_CHAT: to the players in shouting range.
void shout_chat(EntitySystem&, Entity, const RoseCommon::Packet::CliShoutChat&);
// PAKSW_ANNOUNCE_CHAT from another map (a GM's /broadcast): to everyone here.
void announce_chat_srv(EntitySystem&, Entity, const RoseCommon::Packet::SrvAnnounceChat&);
}  // namespace Chat
