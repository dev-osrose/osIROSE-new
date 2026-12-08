#pragma once

#include "cli_whisper_chat.h"

class CCharServer;
class User;

// Chat the maps pass on for the character server to route.
namespace Char {
// A whisper to someone not on the sender's map: to it, wherever it is, or,
// when it is not online, back to the sender with no line, which its client
// shows as not online (CWS_Client::Recv_cli_WHISPER).
void whisper(const RoseCommon::Packet::CliWhisperChat& packet, CCharServer& server, User& user);
}  // namespace Char
