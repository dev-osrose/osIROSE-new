#include "chatroom_requests.h"

#include "ccharserver.h"

namespace Char {
using RoseCommon::Packet::CliChatroom;

namespace {
// A password is sent only when there is one.
std::optional<std::string> password(const std::vector<std::string>& sent) {
  return sent.empty() ? std::nullopt : std::optional{sent.front()};
}
}  // namespace

void chatroom(const CliChatroom& packet, CCharServer& server, User& user) {
  auto& rooms = server.chatrooms();
  const auto me = user.get_charId();
  Chatrooms::Out out;
  switch (packet.get_action()) {
    case CliChatroom::LIST: rooms.list(me, packet.get_room_type(), packet.get_from_id(), out); break;
    case CliChatroom::MAKE:
      rooms.make(me, user.get_name(), packet.get_max_users(), packet.get_title(), password(packet.get_password()), out);
      break;
    case CliChatroom::JOIN:
      rooms.join(me, user.get_name(), packet.get_room_id(), password(packet.get_password()), out);
      break;
    case CliChatroom::LEAVE: rooms.leave(me, out); break;
    case CliChatroom::KICK: rooms.kick(me, packet.get_user(), out); break;
    default: return;
  }
  server.send(out);
}

void chatroom_message(const RoseCommon::Packet::CliChatroomMessage& packet, CCharServer& server, User& user) {
  Chatrooms::Out out;
  server.chatrooms().say(user.get_charId(), packet.get_message(), out);
  server.send(out);
}
}  // namespace Char
