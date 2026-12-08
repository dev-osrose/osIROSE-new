#pragma once

#include "cli_messenger.h"
#include "cli_messenger_chat.h"

class CCharServer;
class User;

// The friends list packets a client sends on its world server connection.
namespace Char {
void messenger(const RoseCommon::Packet::CliMessenger& packet, CCharServer& server, User& user);
void messenger_chat(const RoseCommon::Packet::CliMessengerChat& packet, CCharServer& server, User& user);
}  // namespace Char
