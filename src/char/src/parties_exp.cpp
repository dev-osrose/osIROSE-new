#include "parties.h"

namespace Parties {

void Core::kill(CharId by, int mob_level, int a, int b, Clock::time_point now, Out& out) {
  auto* party = led_by(by);
  if (!party || party->level >= max_level) return;
  const auto waned = waned_exp(party->level, party->members.size(), now - party->last_kill);
  party->last_kill = now;
  uint32_t exp = waned > party->exp ? 0 : party->exp - waned;
  exp += kill_exp(mob_level - average_level(*party), a, b);
  bool up = false;
  if (const auto need = need_exp(party->level); exp >= need) {
    exp -= need;
    ++party->level;
    up = true;
  }
  if (exp == party->exp && !up) return;
  party->exp = exp;
  for (const auto m : party->members) tell_level(m, *party, up, out);
  // The maps fill the members up on a new level.
  if (up) tell_maps(*party, out);
}

}  // namespace Parties
