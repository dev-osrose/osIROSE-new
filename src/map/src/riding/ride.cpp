#include "riding/ride.h"

#include "skills/effects.h"

#include "combat/battle_stats.h"
#include "combat/speed.h"
#include "components/basic_info.h"
#include "components/computed_values.h"
#include "components/destination.h"
#include "components/inventory.h"
#include "components/item.h"
#include "components/on_cart.h"
#include "components/position.h"
#include "components/target.h"
#include "entity_system.h"
#include "items/bag.h"
#include "items/repair.h"
#include "outbox.h"
#include "riding/riding.h"
#include "riding/two_seats.h"

#include "srv_equip_item_ride.h"
#include "srv_ride_state_change.h"
#include "srv_set_item.h"
#include "srv_set_item_life.h"
#include "srv_toggle_move.h"

#include <algorithm>

using namespace RoseCommon;
using namespace RoseCommon::Packet;

namespace Riding {
namespace {
constexpr uint16_t fuel_per_value = 10;
constexpr int32_t arms_wear_from = 600;  // RANDOM(710) + 1 against durability + 600
constexpr int32_t hit_wears_one_in = 400, hit_wears_below = 100;  // one time in four
constexpr int32_t body_from = 51, legs_from = 21;

uint16_t id_of(const Registry& registry, Entity entity) { return registry.get<Component::BasicInfo>(entity).id; }

void get_off(Registry& registry, Entity entity) {
  auto& values = registry.get<Component::ComputedValues>(entity);
  const auto* cart = registry.try_get<Component::OnCart>(entity);
  values.moveMode = cart ? cart->on_foot : MoveMode::RUN;
  registry.remove<Component::OnCart>(entity);
}

// The engine uses its fuel; the client hears of it when it crosses a ten.
// Run dry, the cart stops.
void burn_fuel(Registry& registry, Entity entity) {
  const auto engine = part(registry, entity, ENGINE);
  if (engine == entt::null) return;
  auto& life = registry.get<Component::Item>(engine).life;
  const auto fuel = use_fuel(life, registry.get<ItemDef>(engine).fuel_use);
  if (fuel.tell) {
    registry.ctx<Outbox>().send(Outbox::To::Entity, entity,
                                SrvSetItemLife::create(static_cast<uint16_t>(first_slot + ENGINE), life));
  }
  if (fuel.empty) {
    registry.remove<Component::Destination>(entity);
    Battle::refresh(registry, entity);
  }
}

// Whether the map `entity` is on refuses its mounted body.
bool map_refuses(const Registry& registry, Entity entity) {
  const auto body = part(registry, entity, BODY);
  if (body == entt::null) return false;
  const auto& refusing = registry.ctx<std::shared_ptr<const GameData>>()->riding_refused;
  const auto flag = refusing.find(registry.get<Component::Position>(entity).map);
  return flag != refusing.end() && refused(registry.get<ItemDef>(body).subtype, flag->second);
}
}  // namespace

void mount_part(EntitySystem& es, Entity entity, const CliEquipItemRide& packet) {
  auto& registry = es.registry();
  const size_t index = packet.get_slot(), from = packet.get_index();
  if (index >= PARTS || (from != 0 && (from < bag_first || from > bag_last))) return;
  const size_t slot = first_slot + index;
  auto& items = registry.get<Component::Inventory>(entity).items;
  std::array<size_t, 2> changed{slot, from};
  if (from == 0) {
    // Back into the riding page, not while riding.
    if (items[slot] == entt::null || riding(registry, entity)) return;
    const auto to = Items::room_for(registry, entity, registry.get<ItemDef>(items[slot]), 1);
    if (!to) return;
    std::swap(items[slot], items[*to]);
    changed[1] = *to;
  } else {
    if (items[from] == entt::null || !can_mount(registry, entity, items[from], index)) return;
    std::swap(items[slot], items[from]);
  }
  Battle::refresh(registry, entity);

  auto& outbox = registry.ctx<Outbox>();
  auto set = SrvSetItem::create();
  for (const auto at : changed) {
    SrvSetItem::IndexAndItem shown;
    shown.set_index(static_cast<uint8_t>(at));
    shown.set_item(es.item_to_item<SrvSetItem>(items[at]));
    set.add_items(shown);
  }
  outbox.send(Outbox::To::Entity, entity, std::move(set));
  const auto id = id_of(registry, entity);
  outbox.send(Outbox::To::Nearby, entity,
              SrvEquipItemRide::create(id, static_cast<SrvEquipItemRide::EquippedPositionRide>(index), es.item_to_equipped<SrvEquipItemRide>(items[slot]),
                                       Battle::base_run_speed(registry, entity)));
  // The cart's health as its client counts it: all its parts give (a swap
  // fills it up, as the original did).
  const auto health = static_cast<int16_t>(std::min<int32_t>(cart_max_hp(registry, entity), INT16_MAX));
  outbox.send(Outbox::To::Entity, entity, SrvRideStateChange::create(1, 0, health, id));
}

void toggle_ride(EntitySystem& es, Entity entity) {
  auto& registry = es.registry();
  // A guest gets out.
  if (passenger(registry, entity)) return let_out(registry, entity);
  auto& values = registry.get<Component::ComputedValues>(entity);
  if (riding(registry, entity)) {
    get_off(registry, entity);
    let_out(registry, entity);
  } else {
    if (!can_ride(registry, entity) || map_refuses(registry, entity)) return;
    registry.emplace_or_replace<Component::OnCart>(entity,
                                                   values.moveMode == MoveMode::WALK ? MoveMode::WALK : MoveMode::RUN);
    values.moveMode = MoveMode::DRIVE;
    values.command = Command::STOP;
    burn_fuel(registry, entity);
  }
  // A fight on foot does not go on from the cart, nor the other way.
  registry.remove<Component::Target>(entity);
  // The good states go, untold: the client clears its own (ClearStateByDriveCart).
  if (auto* states = registry.try_get<Component::States>(entity)) Effects::clear_all_good(*states);
  Battle::refresh(registry, entity);
  values.runSpeed = Battle::move_speed(registry, entity);
  auto shown = SrvToggleMove::create(static_cast<SrvToggleMove::ToggleMoveState>(values.moveMode));
  shown.set_object_id(id_of(registry, entity));
  shown.set_run_speed(Battle::base_run_speed(registry, entity));
  registry.ctx<Outbox>().send(Outbox::To::Nearby, entity, std::move(shown));
}

bool refuel(Registry& registry, Entity entity, int32_t value) {
  const auto engine = part(registry, entity, ENGINE);
  if (engine == entt::null) return false;
  auto& life = registry.get<Component::Item>(engine).life;
  const auto more = std::clamp<int64_t>(int64_t{value} * fuel_per_value, 0, max_fuel);
  life = static_cast<uint16_t>(std::min<int64_t>(life + more, max_fuel));
  registry.ctx<Outbox>().send(Outbox::To::Entity, entity,
                              SrvSetItemLife::create(static_cast<uint16_t>(first_slot + ENGINE), life));
  Battle::refresh(registry, entity);
  return true;
}

void arrive(Registry& registry, Entity entity) {
  if (!riding(registry, entity) || !map_refuses(registry, entity)) return;
  get_off(registry, entity);
  let_out(registry, entity);
}

void wear_cart(Registry& registry, Entity entity, const Battle::Roll& roll) {
  burn_fuel(registry, entity);
  const auto arms = part(registry, entity, ARMS);
  if (arms != entt::null && roll(710) >= registry.get<Component::Item>(arms).durability + arms_wear_from) {
    Items::wear(registry, entity, first_slot + ARMS);
  }
}

void wear_cart_parts(Registry& registry, Entity entity, int32_t damage, const Battle::Roll& roll) {
  const auto pick = roll(hit_wears_one_in);
  if (pick > hit_wears_below) return;
  const size_t index = pick >= body_from ? BODY : pick >= legs_from ? LEGS : ARMS;
  const auto worn = part(registry, entity, index);
  if (worn == entt::null) return;
  const auto& item = registry.get<Component::Item>(worn);
  if (item.life == 0) return;
  const int32_t against = item.durability + 10 - static_cast<int32_t>(static_cast<float>(damage) * 0.1f);
  if (roll(120) - against >= 0) Items::wear(registry, entity, first_slot + index);
}
}  // namespace Riding
