#pragma once

#include "cli_chatroom.h"
#include "cli_chatroom_message.h"

class CCharServer;
class User;

namespace Char {
// PAKCS_CHATROOM: list, make, join, leave, kick.
void chatroom(const RoseCommon::Packet::CliChatroom& packet, CCharServer& server, User& user);
// PAKCS_CHATROOM_MESSAGE: to the room.
void chatroom_message(const RoseCommon::Packet::CliChatroomMessage& packet, CCharServer& server, User& user);
}  // namespace Char
