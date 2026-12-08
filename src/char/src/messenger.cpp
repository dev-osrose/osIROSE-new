#include "messenger.h"

#include "chat_line.h"
#include "srv_messenger.h"
#include "srv_messenger_chat.h"

#include <algorithm>
#include <cctype>

namespace Messenger {
using namespace RoseCommon::Packet;
using Action = SrvMessenger::MessengerAction;

namespace {
bool same_name(const std::string& a, const std::string& b) {
  return std::ranges::equal(a, b, [](unsigned char x, unsigned char y) { return std::tolower(x) == std::tolower(y); });
}

std::shared_ptr<SrvMessenger> packet(Action action) { return std::make_shared<SrvMessenger>(SrvMessenger::create(action)); }

std::shared_ptr<SrvMessenger> with_name(Action action, const std::string& name) {
  auto p = packet(action);
  p->set_name(name);
  return p;
}
}  // namespace

void Core::online(CharId who, const std::string& name, Out& out) {
  if (people_.contains(who)) return;
  people_[who] = Person{name, std::nullopt};
  out.effects.push_back({Effect::Kind::Load, who, 0});
}

void Core::loaded(CharId who, std::vector<Friend> list, Out& out) {
  const auto it = people_.find(who);
  if (it == people_.end()) return;  // gone again meanwhile
  it->second.friends = std::move(list);
  std::vector<SrvMessenger::MessengerFriend> rows;
  for (const auto& f : friends(who)) {
    SrvMessenger::MessengerFriend row;
    row.set_tag(f.id).set_status(static_cast<SrvMessenger::MessengerStatus>(status_to(who, f.id))).set_name(f.name);
    rows.push_back(row);
  }
  auto shown = packet(Action::LIST);
  shown->set_friends(rows);
  send(who, shown, out);
  tell_friends(who, SrvMessenger::ONLINE, out);
}

void Core::offline(CharId who, Out& out) {
  if (!people_.contains(who)) return;
  tell_friends(who, SrvMessenger::OFFLINE, out);
  people_.erase(who);
  asked_.erase(who);
  for (auto& [_, askers] : asked_) std::erase(askers, who);
}

void Core::ask(CharId from, const std::string& name, Out& out) {
  const auto me = people_.find(from);
  if (me == people_.end()) return;
  const auto to = named(name);
  if (!to) return send(from, with_name(Action::NOT_FOUND, name), out);
  if (*to == from) return;
  auto& askers = asked_[*to];
  if (std::ranges::find(askers, from) == askers.end()) askers.push_back(from);
  auto request = with_name(Action::ADD_REQUEST, me->second.name);
  request->set_index(0);  // the answer names the asker; its index is not needed
  send(*to, request, out);
}

void Core::answer(CharId from, const std::string& asker_name, bool accept, Out& out) {
  const auto asker = named(asker_name);
  const auto askers = asked_.find(from);
  if (!asker || askers == asked_.end()) return;
  const auto at = std::ranges::find(askers->second, *asker);
  if (at == askers->second.end()) return;  // only an answer to a request it has
  askers->second.erase(at);
  if (!accept) return send(*asker, with_name(Action::ADD_REJECT, people_.at(from).name), out);

  const auto loaded_with_room = [this](CharId id, CharId other) {
    const auto& p = people_.at(id);
    return p.friends && (std::ranges::any_of(*p.friends, [other](const Friend& f) { return f.id == other; }) ||
                         p.friends->size() < max_friends);
  };
  if (!loaded_with_room(from, *asker) || !loaded_with_room(*asker, from)) return;
  for (const auto& [me, other] : {std::pair{from, *asker}, std::pair{*asker, from}}) {
    auto& list = *people_.at(me).friends;
    const auto row = std::ranges::find_if(list, [other](const Friend& f) { return f.id == other; });
    if (row != list.end()) {
      row->lists_me = true;
    } else {
      list.push_back({other, people_.at(other).name, true});
    }
  }
  out.effects.push_back({Effect::Kind::AddPair, *asker, from});
  for (const auto& [me, other] : {std::pair{*asker, from}, std::pair{from, *asker}}) {
    auto added = with_name(Action::ADD_ACCEPT, people_.at(other).name);
    added->set_tag(other).set_status(SrvMessenger::ONLINE);
    send(me, added, out);
  }
}

void Core::remove(CharId who, CharId friend_id, Out& out) {
  const auto me = people_.find(who);
  if (me == people_.end() || !me->second.friends) return;
  if (std::erase_if(*me->second.friends, [friend_id](const Friend& f) { return f.id == friend_id; }) == 0) return;
  out.effects.push_back({Effect::Kind::Remove, who, friend_id});
  // The other, if on and listing it, keeps the row, shown so.
  const auto other = people_.find(friend_id);
  if (other == people_.end() || !other->second.friends) return;
  for (auto& f : *other->second.friends) {
    if (f.id != who) continue;
    f.lists_me = false;
    auto gone = packet(Action::CHANGE_STATUS);
    gone->set_tag(who).set_status(SrvMessenger::DELETED);
    send(friend_id, gone, out);
  }
}

void Core::chat(CharId from, CharId to, const std::string& text, Out& out) {
  if (!is_online(to) || !lists(from, to) || !lists(to, from)) return;
  send(to, std::make_shared<SrvMessengerChat>(SrvMessengerChat::create(from, Chat::line(text))), out);
}

std::optional<CharId> Core::named(const std::string& name) const {
  for (const auto& [id, p] : people_) {
    if (same_name(p.name, name)) return id;
  }
  return std::nullopt;
}

const std::vector<Friend>& Core::friends(CharId who) const {
  static const std::vector<Friend> none;
  const auto it = people_.find(who);
  return it != people_.end() && it->second.friends ? *it->second.friends : none;
}

bool Core::lists(CharId a, CharId b) const {
  const auto it = people_.find(a);
  if (it != people_.end() && it->second.friends) {
    return std::ranges::any_of(*it->second.friends, [b](const Friend& f) { return f.id == b; });
  }
  return std::ranges::any_of(friends(b), [a](const Friend& f) { return f.id == a && f.lists_me; });
}

uint8_t Core::status_to(CharId who, CharId friend_id) const {
  if (!lists(friend_id, who)) return SrvMessenger::DELETED;
  return is_online(friend_id) ? SrvMessenger::ONLINE : SrvMessenger::OFFLINE;
}

void Core::tell_friends(CharId who, uint8_t status, Out& out) const {
  for (const auto& f : friends(who)) {
    if (!is_online(f.id) || !lists(f.id, who)) continue;
    auto told = packet(Action::CHANGE_STATUS);
    told->set_tag(who).set_status(static_cast<SrvMessenger::MessengerStatus>(status));
    send(f.id, told, out);
  }
}

void Core::send(CharId to, std::shared_ptr<RoseCommon::CRosePacket> packet, Out& out) const {
  if (is_online(to)) out.sends.push_back({to, std::move(packet)});
}

}  // namespace Messenger
