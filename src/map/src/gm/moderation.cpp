#include "entity_system.h"

#include "call.h"

// /kick, /mute and /unmute: a GM moderates a player on any map.
namespace Gm {
namespace {
using RoseCommon::Packet::IscGm;

// The longest mute a GM gives, in minutes: a week.
constexpr uint16_t mute_max_minutes = 7 * 24 * 60;

IscGm request(IscGm::Action action, uint16_t minutes = 0) {
  return IscGm::create(action, "", 0, minutes, 0, 0, 0, "");
}
}  // namespace

std::string kick(Call& call) {
  if (const auto why = arguments(call, 1, 1)) return *why;
  if (is_me(call, call.args[0])) return "You cannot kick yourself";
  return ask(call, call.args[0], request(IscGm::KICK));
}

// The reason after the minutes is only for the GM log, which has the line.
std::string mute(Call& call) {
  if (const auto why = arguments(call, 2, SIZE_MAX)) return *why;
  const auto minutes = number<uint16_t>(call.args[1]);
  if (!minutes || *minutes == 0 || *minutes > mute_max_minutes) {
    return invalid(call, call.args[1], "number of minutes", "1-10080 (a week)");
  }
  // Not oneself: a muted GM would lift it, or swap it for a shorter one.
  if (is_me(call, call.args[0])) return "You cannot mute or unmute yourself";
  return ask(call, call.args[0], request(IscGm::MUTE, *minutes));
}

std::string unmute(Call& call) {
  if (const auto why = arguments(call, 1, 1)) return *why;
  if (is_me(call, call.args[0])) return "You cannot mute or unmute yourself";
  return ask(call, call.args[0], request(IscGm::UNMUTE));
}

}  // namespace Gm
