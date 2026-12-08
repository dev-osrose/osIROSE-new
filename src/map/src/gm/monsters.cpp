#include "entity_system.h"

#include "combat/damage.h"
#include "components/basic_info.h"
#include "components/caller.h"
#include "components/combat.h"
#include "components/destination.h"
#include "components/life.h"
#include "components/mob.h"
#include "components/position.h"
#include "components/spawner.h"
#include "components/target.h"
#include "dataconsts.h"
#include "call.h"
#include "outbox.h"
#include "srv_damage.h"

#include <spdlog/fmt/fmt.h>

#include <algorithm>
#include <chrono>
#include <cmath>

// /mon, /killall and /regen: monsters made and unmade around the GM, and
// its map's spawn points stopped or started.
namespace Gm {
namespace {
constexpr uint32_t mon_max = 50;            // monsters one /mon spawns
constexpr int32_t mon_range = 500;          // how far around the GM, in units
constexpr float killall_max_metres = 1000;  // the farthest /killall reaches
constexpr auto buried_after = std::chrono::seconds(5);

// `monster` dies at once, by no one: no experience, drop or quest kill.
void slay(EntitySystem& es, Entity monster) {
  auto& registry = es.registry();
  auto& life = registry.get<Component::Life>(monster);
  const auto damage = static_cast<uint32_t>(life.hp);
  life.hp = 0;
  registry.remove<Component::Combat, Component::Target, Component::Destination>(monster);
  registry.ctx<Outbox>().send(Outbox::To::Nearby, monster,
                              RoseCommon::Packet::SrvDamage::create(0, registry.get<Component::BasicInfo>(monster).id,
                                                                    damage, RoseCommon::DAMAGE_ACTION_DEAD));
  es.add_timer(buried_after, [monster](EntitySystem& es) { es.delete_entity(monster); });
}
}  // namespace

std::string monsters(Call& call) {
  if (const auto why = arguments(call, 1, 3)) return *why;
  const auto id = number<uint16_t>(call.args[0]);
  if (!id) return invalid(call, call.args[0], "monster id", "a whole number, 0-65535");
  const auto count = call.args.size() > 1 ? number<uint32_t>(call.args[1]) : std::optional<uint32_t>{1};
  if (!count) return invalid(call, call.args[1], "count", "a whole number; at most 50 spawn");
  // An owner: "mine" (the GM) or a player here by name, its caller as a
  // summoner would be; spawned around it.
  std::optional<Target> owner;
  if (call.args.size() > 2) {
    owner = call.args[2] == "mine" ? player(call, nullptr, "/mon") : player(call, &call.args[2], "/mon");
    if (!*owner) return owner->error;
  }
  auto& registry = call.es.registry();
  const auto& at = registry.get<Component::Position>(owner ? owner->entity : call.gm);
  const auto roll = Battle::dice();
  const auto offset = [&roll] { return static_cast<float>(roll(2 * mon_range + 1) - 1 - mon_range); };
  uint32_t made = 0;
  for (; made < std::clamp(*count, 1u, mon_max); ++made) {
    const float x = at.x + offset();
    const auto mob = call.es.spawn_mob(*id, at.map, x, at.y + offset());
    if (mob == entt::null) break;
    if (owner) registry.emplace<Component::Caller>(mob, owner->entity);
  }
  if (made == 0) return fmt::format("No monster {}", *id);
  if (!owner) return fmt::format("{} of monster {} spawned around you", made, *id);
  if (owner->entity == call.gm) return fmt::format("{} of monster {} spawned around you, yours", made, *id);
  return fmt::format("{} of monster {} spawned around {}, theirs", made, *id, owner->name);
}

std::string killall(Call& call) {
  if (const auto why = arguments(call, 1, 1)) return *why;
  const auto metres = number<float>(call.args[0]);
  if (!metres || !(*metres > 0) || *metres > killall_max_metres) {
    return invalid(call, call.args[0], "distance", "metres, more than 0 up to 1000");
  }
  auto& registry = call.es.registry();
  const auto& at = registry.get<Component::Position>(call.gm);
  const float reach = *metres * units_per_metre;
  std::vector<Entity> doomed;
  const auto view = registry.view<const Component::Mob, const Component::Life, const Component::Position>();
  for (const auto [monster, mob, life, pos] : view.each()) {
    if (life.hp > 0 && pos.map == at.map && std::hypot(pos.x - at.x, pos.y - at.y) <= reach) doomed.push_back(monster);
  }
  for (const auto monster : doomed) slay(call.es, monster);
  return fmt::format("{} {} killed within {} m", doomed.size(), doomed.size() == 1 ? "monster" : "monsters", *metres);
}

std::string regen(Call& call) {
  if (const auto why = arguments(call, 1, 1)) return *why;
  if (call.args[0] != "on" && call.args[0] != "off") return wrong(call, "'" + call.args[0] + "' is not on or off");
  const bool on = call.args[0] == "on";
  auto& registry = call.es.registry();
  bool changed = false;
  for (const auto spawner : registry.view<Component::Spawner>()) {
    changed |= registry.all_of<Component::RegenOff>(spawner) == on;
    if (on) {
      registry.remove<Component::RegenOff>(spawner);
    } else {
      registry.emplace_or_replace<Component::RegenOff>(spawner);
    }
  }
  return fmt::format("Spawn points on map {}:{} {}", registry.get<Component::Position>(call.gm).map,
                     changed ? "" : " already", call.args[0]);
}

}  // namespace Gm
