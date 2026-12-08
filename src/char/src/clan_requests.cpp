#include "clan_requests.h"

#include "ccharserver.h"
#include "chat_line.h"
#include "clan_packets.h"

#include <chrono>

void Char::clan_command(const RoseCommon::Packet::CliClanCommand& packet, CCharServer& server, User& user) {
  using Command = RoseCommon::Packet::CliClanCommand;
  auto& clans = server.clans();
  const auto me = user.get_charId();
  Clans::Out out;
  switch (packet.get_command()) {
    case Command::CREATE:
      clans.create(me, packet.get_name(), packet.get_slogan(), packet.get_mark_back(), packet.get_mark_center(), out);
      break;
    case Command::INFO: clans.info(me, out); break;
    case Command::INVITE: clans.invite(me, packet.get_name(), out); break;
    case Command::REMOVE: clans.kick(me, packet.get_name(), out); break;
    case Command::PROMOTE: clans.step_rank(me, packet.get_name(), true, out); break;
    case Command::DEMOTE: clans.step_rank(me, packet.get_name(), false, out); break;
    case Command::MOTD: clans.set_notice(me, packet.get_text(), out); break;
    case Command::QUIT: clans.quit(me, out); break;
    case Command::ROSTER: clans.roster(me, out); break;
    case Command::LEADER: clans.hand_over(me, packet.get_name(), out); break;
    case Command::DISBAND: clans.disband(me, out); break;
    case Command::INVITE_REPLY_YES:
    case Command::INVITE_REPLY_NO:
      clans.answer(me, packet.get_inviter(), packet.get_command() == Command::INVITE_REPLY_YES, out);
      break;
    case Command::SLOGAN: clans.set_slogan(me, packet.get_text(), out); break;
    case Command::MEMBER_JOB_LEVEL:
      // The level is the server's; the job, shown in the roster only, the
      // client's (a job change is not told the character server).
      user.set_job(packet.get_job());
      clans.online(me, user.get_name(), static_cast<int16_t>(user.get_level()), user.get_job(), out);
      break;
    default: return;
  }
  server.send(std::move(out));
}

void Char::clan_chat(const RoseCommon::Packet::CliClanChat& packet, CCharServer& server, User& user) {
  Clans::Out out;
  server.clans().chat(user.get_charId(), Chat::line(packet.get_message()), out);
  server.send(std::move(out));
}

void Char::clan_mark_set(const RoseCommon::Packet::CliClanIconSet& packet, CCharServer& server, User& user) {
  Clans::Out out;
  server.clans().set_mark(user.get_charId(), packet.get_data(), out);
  server.send(std::move(out));
}

void Char::clan_mark_req(const RoseCommon::Packet::CliClanIconReq& packet, CCharServer& server, User& user) {
  Clans::Out out;
  server.clans().ask_mark(user.get_charId(), packet.get_id(), Clans::Clock::now(), out);
  server.send(std::move(out));
}

void Char::clan_mark_time(const RoseCommon::Packet::CliClanIconTimestamp&, CCharServer& server, User& user) {
  Clans::Out out;
  server.clans().mark_time(user.get_charId(), out);
  server.send(std::move(out));
}

void Char::clan_adjust(const RoseCommon::Packet::IscClanAdjust& packet, CCharServer& server, User& user) {
  const auto now = std::chrono::duration_cast<std::chrono::seconds>(
                       std::chrono::system_clock::now().time_since_epoch()).count();
  Clans::Out out;
  server.clans().adjust(user.get_charId(), static_cast<uint32_t>(now), Clans::Packets::change(packet), out);
  server.send(std::move(out));
}

void Char::clan_member(CCharServer& server, const User& user) {
  Clans::Out out;
  server.clans().online(user.get_charId(), user.get_name(), static_cast<int16_t>(user.get_level()), user.get_job(), out);
  server.send(std::move(out));
}
