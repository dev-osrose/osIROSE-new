#pragma once

#include "crosepacket.h"

#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

// Chat rooms (the original's CChatROOM):
// rooms players make, list, join and talk in, across maps. The character
// server keeps them; not saved, a restart ends them. Requests come in by
// character id; packets for characters' clients come out.
namespace Chatrooms {

using CharId = uint32_t;
using RoomId = uint16_t;

// Room ids 1 to 149 (the original's 150 slots, 0 unused).
constexpr RoomId last_room = 149;
// Members a room may hold: what the client can draw.
constexpr uint8_t most_members = 8;
// Rooms in a page of the list.
constexpr size_t page = 15;
constexpr size_t title_max = 32, password_max = 16;

struct Send {
  CharId to = 0;
  std::shared_ptr<RoseCommon::CRosePacket> packet;
};
using Out = std::vector<Send>;

class Core {
 public:
  // A page of rooms of `room_type` (0 any, 1 with a password) from id `from`.
  void list(CharId who, uint8_t room_type, RoomId from, Out& out) const;
  // A new room with `who` its owner (out of its room first).
  void make(CharId who, const std::string& name, uint8_t max, const std::string& title,
            const std::optional<std::string>& password, Out& out);
  void join(CharId who, const std::string& name, RoomId room, const std::optional<std::string>& password, Out& out);
  void leave(CharId who, Out& out);
  // By the owner; `user` the member's id in the room.
  void kick(CharId by, uint32_t user, Out& out);
  // To every member, the sender too.
  void say(CharId who, const std::string& text, Out& out) const;
  void offline(CharId who, Out& out) { leave(who, out); }

 private:
  struct Member {
    CharId who = 0;
    uint16_t id = 0;  // its id in the room, from 1
    std::string name;
  };
  struct Room {
    std::string title;
    std::optional<std::string> password;
    uint8_t max = most_members;
    std::vector<Member> members;  // the owner first
    uint16_t next_id = 2;
  };
  void send(CharId to, std::shared_ptr<RoseCommon::CRosePacket> packet, Out& out) const;

  std::map<RoomId, Room> rooms_;
  std::map<CharId, RoomId> of_;
};

}  // namespace Chatrooms
