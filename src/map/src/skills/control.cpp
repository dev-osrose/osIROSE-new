#include "skills/control.h"

#include "components/basic_info.h"
#include "components/casting.h"
#include "components/combat.h"
#include "components/destination.h"
#include "components/life.h"
#include "components/magic.h"
#include "components/mob.h"
#include "components/position.h"
#include "components/states.h"
#include "components/target.h"
#include "game_data.h"
#include "outbox.h"
#include "skills/effects.h"

#include "data_consts.h"
#include "srv_clear_status.h"

#include <cmath>
#include <memory>

namespace Control {
using namespace Effects::Kind;
namespace {
// Revive protection's status row.
constexpr uint16_t revive_status = 57;
// A shield gives back hits from attackers within this distance.
constexpr float shield_reach = 4000;

// The power of the skill that put the damage shield on `entity`; 0 without
// one.
int32_t shield_power(const Registry& registry, Entity entity) {
  const auto* states = registry.try_get<Component::States>(entity);
  if (!states) return 0;
  const auto it = states->by_kind.find(SHIELD_DAMAGE);
  if (it == states->by_kind.end()) return 0;
  const auto* row = registry.ctx<std::shared_ptr<const GameData>>()->skill(it->second.skill);
  return row ? row->power : 0;
}
}  // namespace

bool has_state(const Registry& registry, Entity entity, uint16_t kind) {
  const auto* states = registry.try_get<Component::States>(entity);
  return states && states->by_kind.contains(kind);
}

bool is_stopped(const Registry& registry, Entity entity) {
  return has_state(registry, entity, SLEEP) || has_state(registry, entity, FAINTING);
}

bool is_hidden(const Registry& registry, Entity entity) {
  return has_state(registry, entity, DISGUISE) || has_state(registry, entity, TRANSPARENT);
}

void end(Registry& registry, Entity entity, uint16_t kind) {
  auto* states = registry.try_get<Component::States>(entity);
  if (!states) return;
  if (const auto it = states->by_kind.find(kind); it != states->by_kind.end()) it->second.ends_at = {};
}

void unmask(Registry& registry, Entity entity) { end(registry, entity, DISGUISE); }

void protect_revived(Registry& registry, Entity entity, std::chrono::steady_clock::time_point now) {
  Effects::apply(registry.get_or_emplace<Component::States>(entity), REVIVE, true,
                 {revive_status, 0, 1, now + revive_protection});
}

bool is_protected(const Registry& registry, Entity entity) { return has_state(registry, entity, REVIVE); }

void state_landed(Registry& registry, Entity entity, Entity by) {
  if (is_stopped(registry, entity)) {
    registry.remove<Component::Target, Component::Destination, Component::Casting>(entity);
  } else if (has_state(registry, entity, TAUNT) && registry.all_of<Component::Mob>(entity) && registry.valid(by)) {
    registry.remove<Component::Destination>(entity);
    registry.emplace_or_replace<Component::Target>(entity, by);
  }
}

void wake(Registry& registry, Entity entity) {
  auto* states = registry.try_get<Component::States>(entity);
  if (!states || !states->by_kind.erase(SLEEP)) return;
  registry.ctx<Outbox>().send(
      Outbox::To::Nearby, entity,
      RoseCommon::Packet::SrvClearStatus::create(registry.get<Component::BasicInfo>(entity).id,
                                                 Effects::flags(*states)));
}

void shield_back(Registry& registry, Entity shielded, Entity attacker, int32_t damage) {
  if (!registry.valid(attacker) || !registry.all_of<Component::Mob>(attacker)) return;
  const auto power = shield_power(registry, shielded);
  if (power == 0 || shield_power(registry, attacker) != 0) return;
  const auto& here = registry.get<Component::Position>(shielded);
  const auto& there = registry.get<Component::Position>(attacker);
  if (here.map != there.map || std::hypot(here.x - there.x, here.y - there.y) > shield_reach) return;
  const auto back = static_cast<int32_t>(static_cast<int64_t>(damage) * power / 100);
  if (back <= 0) return;
  registry.get_or_emplace<Component::Combat>(attacker).addDamage(registry.get<Component::BasicInfo>(shielded).id,
                                                                 RoseCommon::DAMAGE_ACTION_IMMEDIATE, back);
}

void poison(Registry& registry) {
  registry.view<Component::States, Component::Life>().each([](const Component::States& states, Component::Life& life) {
    const auto it = states.by_kind.find(POISONED);
    if (it == states.by_kind.end() || life.hp <= 0) return;
    life.hp = life.hp > it->second.value ? life.hp - it->second.value : 1;
  });
}
}  // namespace Control
