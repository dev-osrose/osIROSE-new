#include "riding/two_seats.h"

#include "combat/speed.h"
#include "combat/weight.h"
#include "components/basic_info.h"
#include "components/client.h"
#include "components/computed_values.h"
#include "components/destination.h"
#include "components/position.h"
#include "components/target.h"
#include "components/two_seats.h"
#include "entity_system.h"
#include "outbox.h"
#include "riding/riding.h"

#include "srv_toggle_move.h"

#include <cmath>
#include <vector>

using namespace RoseCommon;
using namespace RoseCommon::Packet;
using Action = CliRideRequest::RideAction;

namespace Riding {
namespace {
uint16_t id_of(const Registry& registry, Entity entity) { return registry.get<Component::BasicInfo>(entity).id; }

SrvRideRequest reply(SrvRideRequest::RideAction action, const CliRideRequest& request) {
  return SrvRideRequest::create(action, request.get_owner(), request.get_guest());
}

void tell_one(Registry& registry, Entity to, SrvRideRequest::RideAction action, const CliRideRequest& request) {
  registry.ctx<Outbox>().send(Outbox::To::Entity, to, reply(action, request));
}

// The player with object id `id` that `entity` sees, or the driver that asked
// it along, who may have driven off since. Anyone else is not found, or the
// answer would say that they are there.
Entity player_here(EntitySystem& es, Entity entity, uint16_t id) {
  auto& registry = es.registry();
  if (const auto* invited = registry.try_get<Component::Invited>(entity);
      invited && registry.valid(invited->by) && id_of(registry, invited->by) == id) {
    return invited->by;
  }
  const auto found = es.get_entity_in_view(entity, id);
  return found != entt::null && registry.all_of<Component::Client>(found) ? found : entt::null;
}

bool near(const Registry& registry, Entity a, Entity b) {
  const auto& at = registry.get<Component::Position>(a);
  const auto& other = registry.get<Component::Position>(b);
  return at.map == other.map && std::hypot(at.x - other.x, at.y - other.y) <= seat_reach;
}

bool has_seat(const Registry& registry, Entity driver) {
  const auto ability = part(registry, driver, ABILITY);
  return riding(registry, driver) && ability != entt::null && registry.get<ItemDef>(ability).ability_type == seat;
}

// The driver asks someone along: driving with a seat, no one carried yet; a
// guest on foot, free and not too loaded.
void ask_along(EntitySystem& es, Entity entity, const CliRideRequest& request) {
  auto& registry = es.registry();
  if (id_of(registry, entity) != request.get_owner() || !has_seat(registry, entity) ||
      registry.all_of<Component::Carrying>(entity)) {
    return;
  }
  const auto guest = player_here(es, entity, request.get_guest());
  if (guest == entt::null || guest == entity || !near(registry, entity, guest)) {
    return tell_one(registry, entity, SrvRideRequest::GUEST_NOT_FOUND, request);
  }
  if (riding(registry, guest) || registry.all_of<Component::Passenger>(guest) ||
      Battle::weight_rate(registry, guest) >= Battle::walk_rate) {
    return;
  }
  registry.emplace_or_replace<Component::Invited>(guest, entity);
  tell_one(registry, guest, SrvRideRequest::REQUEST, request);
}

// The guest takes the seat it was offered, beside the cart still.
void sit_in(EntitySystem& es, Entity entity, const CliRideRequest& request) {
  auto& registry = es.registry();
  const auto owner = player_here(es, entity, request.get_owner());
  if (owner == entt::null) return tell_one(registry, entity, SrvRideRequest::OWNER_NOT_FOUND, request);
  const auto* invited = registry.try_get<Component::Invited>(entity);
  const bool asked = invited && invited->by == owner;
  registry.remove<Component::Invited>(entity);
  if (!asked || !riding(registry, owner) || registry.all_of<Component::Carrying>(owner) || riding(registry, entity) ||
      registry.all_of<Component::Passenger>(entity) || !near(registry, entity, owner)) {
    return;
  }
  registry.remove<Component::Destination, Component::Target>(entity);
  registry.emplace<Component::Passenger>(entity, owner);
  registry.emplace<Component::Carrying>(owner, entity);
  const auto& at = registry.get<Component::Position>(owner);
  es.update_position(entity, at.x, at.y);
  registry.ctx<Outbox>().send(Outbox::To::Nearby, owner, reply(SrvRideRequest::ACCEPT, request));
}
}  // namespace

void ride_request(EntitySystem& es, Entity entity, const CliRideRequest& request) {
  auto& registry = es.registry();
  switch (request.get_action()) {
    case Action::REQUEST:
      return ask_along(es, entity, request);
    case Action::ACCEPT:
      return sit_in(es, entity, request);
    case Action::REFUSE: {
      // Told only to the driver who asked: anyone else would hear refusals
      // of what it never asked.
      const auto* invited = registry.try_get<Component::Invited>(entity);
      const auto by = invited ? invited->by : entt::null;
      registry.remove<Component::Invited>(entity);
      if (by != entt::null && registry.valid(by) && id_of(registry, by) == request.get_owner()) {
        registry.ctx<Outbox>().send(Outbox::To::Nearby, by, reply(SrvRideRequest::REFUSE, request));
      }
      return;
    }
    default:
      return;
  }
}

bool passenger(const Registry& registry, Entity entity) { return registry.all_of<Component::Passenger>(entity); }

void let_out(Registry& registry, Entity entity) {
  Entity guest = entt::null;
  if (const auto* seat = registry.try_get<Component::Passenger>(entity)) {
    if (registry.valid(seat->driver)) registry.remove<Component::Carrying>(seat->driver);
    guest = entity;
  } else if (const auto* carrying = registry.try_get<Component::Carrying>(entity)) {
    guest = carrying->guest;
    registry.remove<Component::Carrying>(entity);
  }
  if (guest == entt::null || !registry.valid(guest)) return;
  registry.remove<Component::Passenger>(guest);
  // Those in view see it stand.
  const auto mode = registry.get<Component::ComputedValues>(guest).moveMode;
  auto stood = SrvToggleMove::create(mode == MoveMode::WALK ? SrvToggleMove::WALK : SrvToggleMove::RUN);
  stood.set_object_id(id_of(registry, guest));
  stood.set_run_speed(Battle::base_run_speed(registry, guest));
  registry.ctx<Outbox>().send(Outbox::To::Nearby, guest, std::move(stood));
}

void carry_passengers(EntitySystem& es) {
  auto& registry = es.registry();
  std::vector<std::pair<Entity, Entity>> seats;
  for (const auto [guest, seat] : registry.view<Component::Passenger>().each()) seats.emplace_back(guest, seat.driver);
  for (const auto& [guest, driver] : seats) {
    if (!registry.valid(driver) || registry.get<Component::Position>(driver).map !=
                                       registry.get<Component::Position>(guest).map) {
      let_out(registry, guest);
      continue;
    }
    const auto& at = registry.get<Component::Position>(driver);
    const auto& here = registry.get<Component::Position>(guest);
    if (at.x != here.x || at.y != here.y) es.update_position(guest, at.x, at.y);
  }
}

std::optional<SrvRideRequest> seated(const Registry& registry, Entity entity) {
  Entity driver = entt::null, guest = entt::null;
  if (const auto* seat = registry.try_get<Component::Passenger>(entity)) {
    driver = seat->driver;
    guest = entity;
  } else if (const auto* carrying = registry.try_get<Component::Carrying>(entity)) {
    driver = entity;
    guest = carrying->guest;
  }
  if (driver == entt::null || !registry.valid(driver) || !registry.valid(guest)) return std::nullopt;
  return SrvRideRequest::create(SrvRideRequest::ACCEPT, id_of(registry, driver), id_of(registry, guest));
}
}  // namespace Riding
