#pragma once

#include "cli_allied_chat.h"
#include "cli_allied_shout_chat.h"
#include "entity.h"

class EntitySystem;

namespace Chat {
// PAKCS_ALLIED_CHAT: to the speaker's team in view (Recv_cli_ALLIED_CHAT).
void allied_chat(EntitySystem&, Entity, const RoseCommon::Packet::CliAlliedChat&);
// PAKCS_ALLIED_SHOUT_CHAT: a shout to the shouter's team only (Recv_cli_ALLIED_SHOUT).
void allied_shout(EntitySystem&, Entity, const RoseCommon::Packet::CliAlliedShoutChat&);
}  // namespace Chat
