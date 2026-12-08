#include "chatrooms.h"

#include "chat_line.h"
#include "srv_chatroom.h"
#include "srv_chatroom_message.h"

#include <algorithm>

namespace Chatrooms {
using RoseCommon::Packet::SrvChatroom;
using RoseCommon::Packet::SrvChatroomMessage;

namespace {
std::shared_ptr<SrvChatroom> told(SrvChatroom::ChatroomResult result) {
  return std::make_shared<SrvChatroom>(SrvChatroom::create(result));
}

SrvChatroom::ChatroomMember member(uint16_t id, const std::string& name) {
  SrvChatroom::ChatroomMember m{};
  m.set_id(id).set_name(name);
  return m;
}

std::string trimmed(const std::string& text) {
  const auto from = text.find_first_not_of(" \t");
  return from == std::string::npos ? std::string{} : text.substr(from, text.find_last_not_of(" \t") - from + 1);
}
}  // namespace

void Core::send(CharId to, std::shared_ptr<RoseCommon::CRosePacket> packet, Out& out) const {
  out.push_back({to, std::move(packet)});
}

void Core::list(CharId who, uint8_t room_type, RoomId from, Out& out) const {
  std::vector<SrvChatroom::Chatroom> listed;
  bool more = false;
  for (auto it = rooms_.lower_bound(std::max<RoomId>(from, 1)); it != rooms_.end(); ++it) {
    const auto& [id, room] = *it;
    const uint8_t kind = room.password ? 1 : 0;
    if (room_type != 0 && kind != room_type) continue;
    if (listed.size() == page) {
      more = true;
      break;
    }
    SrvChatroom::Chatroom r{};
    r.set_room_type(kind).set_id(static_cast<int16_t>(id)).set_users(static_cast<int8_t>(room.members.size()));
    r.set_title(room.title);
    listed.push_back(r);
  }
  auto p = told(more ? SrvChatroom::LIST : SrvChatroom::LIST_END);
  p->set_rooms(listed);
  send(who, p, out);
}

void Core::make(CharId who, const std::string& name, uint8_t max, const std::string& title,
                const std::optional<std::string>& password, Out& out) {
  const auto kept = Chat::cut(trimmed(title), title_max);
  RoomId id = 1;
  while (id <= last_room && rooms_.contains(id)) ++id;
  if (id > last_room || kept.empty()) return send(who, told(SrvChatroom::MAKE_FAILED), out);
  // In a room already: out of it first (the original put it in two).
  leave(who, out);
  Room room{.title = kept, .max = std::clamp<uint8_t>(max, 2, most_members), .members = {{who, 1, name}}};
  if (password && !password->empty()) room.password = Chat::cut(*password, password_max);
  rooms_[id] = std::move(room);
  of_[who] = id;
  auto p = told(SrvChatroom::MADE);
  p->set_id(id).set_title(kept);
  send(who, p, out);
}

void Core::join(CharId who, const std::string& name, RoomId id, const std::optional<std::string>& password,
                Out& out) {
  const auto found = rooms_.find(id);
  if (found == rooms_.end()) return send(who, told(SrvChatroom::NOT_FOUND), out);
  if (found->second.members.size() >= found->second.max) return send(who, told(SrvChatroom::FULL), out);
  if (const auto& want = found->second.password;
      want && (!password || Chat::cut(*password, password_max) != *want)) {
    return send(who, told(SrvChatroom::INVALID_PASSWORD), out);
  }
  if (const auto mine = of_.find(who); mine != of_.end() && mine->second == id) return;
  leave(who, out);
  auto& room = rooms_.at(id);
  // The next id not in use (the counter comes round after 65535).
  auto me = room.next_id;
  while (me == 0 || std::ranges::any_of(room.members, [me](const Member& m) { return m.id == me; })) ++me;
  room.next_id = static_cast<uint16_t>(me + 1);
  std::vector<SrvChatroom::ChatroomMember> already;
  for (const auto& m : room.members) {
    auto came = told(SrvChatroom::USER_ADDED);
    came->set_member(member(me, name));
    send(m.who, came, out);
    already.push_back(member(m.id, m.name));
  }
  room.members.push_back({who, me, name});
  of_[who] = id;
  auto joined = told(SrvChatroom::JOINED);
  joined->set_id(me).set_title(room.title).set_members(already);
  send(who, joined, out);
}

void Core::leave(CharId who, Out& out) {
  const auto mine = of_.find(who);
  if (mine == of_.end()) return;
  const auto id = mine->second;
  of_.erase(mine);
  auto& room = rooms_.at(id);
  const auto gone = std::ranges::find(room.members, who, &Member::who);
  const auto gone_id = gone->id;
  room.members.erase(gone);
  // The next oldest owns it now (nobody is told, as the original).
  for (const auto& m : room.members) {
    auto left = told(SrvChatroom::USER_LEFT);
    left->set_user_id(gone_id);
    send(m.who, left, out);
  }
  if (room.members.empty()) rooms_.erase(id);
}

void Core::kick(CharId by, uint32_t user, Out& out) {
  const auto mine = of_.find(by);
  if (mine == of_.end()) return;
  const auto& members = rooms_.at(mine->second).members;
  if (members.front().who != by) return;
  const auto target = std::find_if(members.begin() + 1, members.end(), [user](const Member& m) { return m.id == user; });
  if (target == members.end()) return;
  const auto [who, id] = std::pair{target->who, target->id};
  auto kicked = told(SrvChatroom::KICKED);
  kicked->set_user_id(id);
  send(who, kicked, out);
  // Out of the room (the original left it able to talk there).
  leave(who, out);
}

void Core::say(CharId who, const std::string& text, Out& out) const {
  const auto mine = of_.find(who);
  if (mine == of_.end()) return;
  const auto& members = rooms_.at(mine->second).members;
  const auto from = std::ranges::find(members, who, &Member::who)->id;
  const auto line = Chat::line(text);
  for (const auto& m : members) {
    send(m.who, std::make_shared<SrvChatroomMessage>(SrvChatroomMessage::create(from, line)), out);
  }
}

}  // namespace Chatrooms
