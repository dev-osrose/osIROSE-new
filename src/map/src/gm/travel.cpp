#include "entity_system.h"

#include "components/basic_info.h"
#include "components/client.h"
#include "components/position.h"
#include "game_data.h"
#include "call.h"

#include <spdlog/fmt/fmt.h>

// /tp, /goto, /summon and /pos: moving about the maps, and where one is.
namespace Gm {

std::string teleport(Call& call) {
  if (const auto why = arguments(call, 3, 4)) return *why;
  const auto map = number<uint16_t>(call.args[0]);
  if (!map || *map == 0) return invalid(call, call.args[0], "map", "a map number, 1 or more");
  const auto x = number<float>(call.args[1]);
  if (!x) return invalid(call, call.args[1], "x", "metres, as /pos shows them");
  const auto y = number<float>(call.args[2]);
  if (!y) return invalid(call, call.args[2], "y", "metres, as /pos shows them");
  auto& registry = call.es.registry();
  auto who = call.gm;
  if (call.args.size() == 4) {
    const auto id = number<uint16_t>(call.args[3]);
    if (!id) return invalid(call, call.args[3], "object id", "a whole number, 0-65535");
    who = call.es.get_entity_from_id(*id);
    const auto here = registry.get<Component::Position>(call.gm).map;
    if (who == entt::null || !registry.all_of<Component::Client>(who) ||
        registry.get<Component::Position>(who).map != here) {
      return fmt::format("No player {} on this map", *id);
    }
    if (const auto why = above(call, who)) return *why;
  }
  // Without zone_data.json, every map is taken on trust.
  const auto& data = call.es.game_data();
  if (!data.planets.empty() && !data.planet(*map)) return fmt::format("No map {}", *map);
  call.es.teleport_entity(who, *x * units_per_metre, *y * units_per_metre, *map);
  return fmt::format("Teleported to map {} ({} m, {} m)", *map, *x, *y);
}

std::string go_to(Call& call) {
  using RoseCommon::Packet::IscGm;
  if (const auto why = arguments(call, 1, 1)) return *why;
  if (is_me(call, call.args[0])) return "That is you";
  return ask(call, call.args[0], IscGm::create(IscGm::GOTO, "", 0, 0, 0, 0, 0, ""));
}

std::string summon(Call& call) {
  using RoseCommon::Packet::IscGm;
  if (const auto why = arguments(call, 1, 1)) return *why;
  if (is_me(call, call.args[0])) return "That is you";
  const auto& pos = call.es.registry().get<Component::Position>(call.gm);
  return ask(call, call.args[0], IscGm::create(IscGm::SUMMON, "", 0, 0, pos.map, pos.x, pos.y, ""));
}

std::string position(Call& call) {
  if (const auto why = arguments(call, 0, 0)) return *why;
  const auto& pos = call.es.registry().get<Component::Position>(call.gm);
  return fmt::format("Map {} at ({}, {}), ({} m, {} m)", pos.map, pos.x, pos.y, pos.x / units_per_metre,
                     pos.y / units_per_metre);
}

}  // namespace Gm
