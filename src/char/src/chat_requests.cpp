#include "chat_requests.h"

#include "ccharserver.h"
#include "srv_whisper_chat.h"

void Char::whisper(const RoseCommon::Packet::CliWhisperChat& packet, CCharServer& server, User& user) {
  using RoseCommon::Packet::SrvWhisperChat;
  if (packet.get_message().empty()) return;
  if (const auto to = server.get_user(packet.get_target())) {
    server.send_char(**to, SrvWhisperChat::create(user.get_name(), packet.get_message()));
  } else {
    server.send_char(user, SrvWhisperChat::create(packet.get_target(), ""));
  }
}
