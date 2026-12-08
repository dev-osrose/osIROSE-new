#pragma once

#include "components/client.h"
#include "gm/commands.h"
#include "kit/test_kit.h"
#include "srv_whisper_chat.h"

#include <string>

// Running GM command lines in tests: what the server whispers back.
namespace GmKit {

// The access levels of accounts.access the commands use.
constexpr uint16_t player = 1, gm = 200, admin = 300;

inline Entity character(EntitySystem& es, uint16_t id, uint16_t level, float x = 520000, float y = 520000) {
  const auto entity = TestKit::character(es, id, x, y);
  es.registry().get<Component::Client>(entity).access_level = level;
  return entity;
}

// Runs `line` for `entity` and returns the server's answer to it: its
// whispers in order, a line each ("" for none); the outbox is emptied first.
inline std::string say(EntitySystem& es, Entity entity, const std::string& line) {
  auto& messages = es.registry().ctx<Outbox>().messages;
  messages.clear();
  Gm::execute(es, entity, line);
  std::string answer;
  for (const auto& m : messages) {
    if (m.to != Outbox::To::Entity || m.entity != entity) continue;
    if (const auto* w = dynamic_cast<const RoseCommon::Packet::SrvWhisperChat*>(m.packet.get())) {
      answer += (answer.empty() ? "" : "\n") + w->get_message();
    }
  }
  return answer;
}

// The answer to a wrong use of `command`: `problem`, then its usage.
inline std::string wrong(const std::string& problem, std::string_view command) {
  return problem + "\nUsage: " + std::string(Gm::find(command)->usage);
}

// The packets of type Packet the last line sent.
template <typename Packet>
std::vector<std::pair<Outbox::Message, const Packet*>> sent(EntitySystem& es) {
  std::vector<std::pair<Outbox::Message, const Packet*>> found;
  for (const auto& m : es.registry().ctx<Outbox>().messages) {
    if (const auto* p = dynamic_cast<const Packet*>(m.packet.get())) found.emplace_back(m, p);
  }
  return found;
}

}  // namespace GmKit
