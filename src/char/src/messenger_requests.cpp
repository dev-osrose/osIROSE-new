#include "messenger_requests.h"

#include "ccharserver.h"

void Char::messenger(const RoseCommon::Packet::CliMessenger& packet, CCharServer& server, User& user) {
  using Action = RoseCommon::Packet::CliMessenger::MessengerAction;
  Messenger::Out out;
  auto& core = server.messenger();
  switch (packet.get_action()) {
    case Action::ADD_REQUEST: core.ask(user.get_charId(), packet.get_name(), out); break;
    case Action::ADD_ACCEPT:
    case Action::ADD_REJECT:
      core.answer(user.get_charId(), packet.get_name(), packet.get_action() == Action::ADD_ACCEPT, out);
      break;
    case Action::DELETE: core.remove(user.get_charId(), packet.get_tag(), out); break;
    default: return;  // blocking and one's own status are not kept
  }
  server.send(std::move(out));
}

void Char::messenger_chat(const RoseCommon::Packet::CliMessengerChat& packet, CCharServer& server, User& user) {
  Messenger::Out out;
  server.messenger().chat(user.get_charId(), packet.get_tag(), packet.get_message(), out);
  server.send(std::move(out));
}
