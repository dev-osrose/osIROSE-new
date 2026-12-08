#include "limits/players.h"

namespace Node {

bool room(Players& players, size_t max, Clock::time_point now, Clock::duration grace) {
  std::lock_guard<std::mutex> lock(players.mutex);
  std::erase_if(players.places,
                [&](const auto& place) { return place.second.connections == 0 && now - place.second.left >= grace; });
  return max == 0 || players.places.size() < max;
}

void hold(Players& players, uint32_t session) {
  std::lock_guard<std::mutex> lock(players.mutex);
  ++players.places[session].connections;
}

void leave(Players& players, uint32_t session, Clock::time_point now) {
  std::lock_guard<std::mutex> lock(players.mutex);
  const auto it = players.places.find(session);
  if (it == players.places.end() || it->second.connections == 0) return;
  if (--it->second.connections == 0) it->second.left = now;
}

}  // namespace Node
