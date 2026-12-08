#pragma once

#include "crosepacket.h"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

// The messenger (the original's CThreadMSGR): each online character's
// friends list, its friends told when it comes and goes, asking someone to
// be a friend and answering, taking one off, chat between friends. The
// character server keeps it; what is to be sent goes out as packets for
// characters' clients, and what the database is to do as effects.
namespace Messenger {

using CharId = uint32_t;

// Friends a list may hold (MAX_FRIEND_COUNT).
constexpr size_t max_friends = 35;

// A friend as the database has it.
struct Friend {
  CharId id = 0;
  std::string name;
  bool lists_me = false;  // it has this character on its list too
};

struct Send {
  CharId to = 0;
  std::shared_ptr<RoseCommon::CRosePacket> packet;
};

// Database work.
struct Effect {
  enum class Kind { Load, AddPair, Remove };
  Kind kind = Kind::Load;
  CharId a = 0;  // whose list (both, for a pair)
  CharId b = 0;  // the friend
  bool operator==(const Effect&) const = default;
};

struct Out {
  std::vector<Send> sends;
  std::vector<Effect> effects;
};

class Core {
 public:
  // Logged in: its list is to be loaded (Load).
  void online(CharId who, const std::string& name, Out& out);
  // Its list from the database: it gets it, its friends hear it came.
  void loaded(CharId who, std::vector<Friend> friends, Out& out);
  // Logged out: its friends hear it went.
  void offline(CharId who, Out& out);

  // MSGR_CMD_APPEND_REQ: the character of that name (any case), online.
  void ask(CharId from, const std::string& name, Out& out);
  // MSGR_CMD_APPEND_ACCEPT / _REJECT to the request of the asker of that name.
  void answer(CharId from, const std::string& asker, bool accept, Out& out);
  // MSGR_CMD_DELETE: `friend_id` off `who`'s list.
  void remove(CharId who, CharId friend_id, Out& out);
  // PAKCS_MESSENGER_CHAT: to a friend online that lists `from` too.
  void chat(CharId from, CharId to, const std::string& text, Out& out);

  bool is_online(CharId who) const { return people_.contains(who); }

 private:
  struct Person {
    std::string name;
    std::optional<std::vector<Friend>> friends;  // none until loaded
  };
  std::optional<CharId> named(const std::string& name) const;
  const std::vector<Friend>& friends(CharId who) const;
  // Whether `a` lists `b`: from `a`'s list when it is on, else from what
  // `b`'s list says of it.
  bool lists(CharId a, CharId b) const;
  uint8_t status_to(CharId who, CharId friend_id) const;
  void tell_friends(CharId who, uint8_t status, Out& out) const;
  void send(CharId to, std::shared_ptr<RoseCommon::CRosePacket> packet, Out& out) const;

  std::unordered_map<CharId, Person> people_;
  std::unordered_map<CharId, std::vector<CharId>> asked_;  // the asked, by whom
};

}  // namespace Messenger
