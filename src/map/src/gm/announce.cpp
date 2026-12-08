#include "entity_system.h"

#include "components/basic_info.h"
#include "call.h"
#include "chat/muted.h"
#include "srv_announce_chat.h"
#include "srv_whisper_chat.h"
#include "utils/name_to_session.h"

// /broadcast and /whisper: to every map, or to one character on any.
namespace Gm {
namespace {
// A muted GM's commands work, but not those that speak.
constexpr const char* muted = "You are muted";
}  // namespace

std::string broadcast(Call& call) {
  if (const auto why = arguments(call, 1, SIZE_MAX)) return *why;
  if (Chat::muted(call.es.registry(), call.gm)) return muted;
  const auto& name = call.es.registry().get<Component::BasicInfo>(call.gm).name;
  call.es.send_to_maps(RoseCommon::Packet::SrvAnnounceChat::create(call.rest, name), {});
  return "Announced on every map";
}

std::string whisper(Call& call) {
  if (const auto why = arguments(call, 2, SIZE_MAX)) return *why;
  if (Chat::muted(call.es.registry(), call.gm)) return muted;
  const auto& to = call.args[0];
  if (!Utils::name_to_session(to)) return "Character " + to + " is not online";
  const auto message = call.rest.substr(call.rest.find(to) + to.size() + 1);
  const auto& name = call.es.registry().get<Component::BasicInfo>(call.gm).name;
  call.es.send_to_chars(RoseCommon::Packet::SrvWhisperChat::create(name, message), {to});
  return "Whispered to " + to;
}

}  // namespace Gm
