#include "systems/movement.h"
#include "skills/casting.h"
#include "skills/control.h"

#include "components/computed_values.h"
#include "components/shop.h"
#include "components/life.h"
#include "components/position.h"
#include "components/stop_allowance.h"
#include "dataconsts.h"

#include <algorithm>
#include <cmath>

namespace {
// What the asleep, the fainted and a shop's owner do not do.
bool ignored_when_stopped(RoseCommon::ePacketType type) {
  using RoseCommon::ePacketType;
  switch (type) {
    case ePacketType::PAKCS_MOUSE_CMD:
    case ePacketType::PAKCS_ATTACK:
    case ePacketType::PAKCS_TOGGLE_MOVE:
    case ePacketType::PAKCS_SET_ANIMATION:
    case ePacketType::PAKCS_SKILL_CAST_SELF:
    case ePacketType::PAKCS_SKILL_CAST_TARGET:
    case ePacketType::PAKCS_SKILL_CAST_POSITION:
    case ePacketType::PAKCS_SKILL_LEVEL_REQ:
    case ePacketType::PAKCS_CRAFT_REQ:
    case ePacketType::PAKCS_CRAFT_ENHANCE_REQ:
    case ePacketType::PAKCS_EQUIP_ITEM:
    case ePacketType::PAKCS_EQUIP_ITEM_RIDE:
    case ePacketType::PAKCS_EQUIP_PROJECTILE:
    case ePacketType::PAKCS_STORE_TRADE_REQ:
    case ePacketType::PAKCS_DROP_ITEM:
    case ePacketType::PAKCS_PICKUP_ITEM_REQ:
    case ePacketType::PAKCS_BANK_LIST_REQ:
    case ePacketType::PAKCS_BANK_MOVE_ITEM:
    case ePacketType::PAKCS_BANK_MOVE_MONEY:
    case ePacketType::PAKCS_REPAIR_NPC:
    case ePacketType::PAKCS_REPAIR_USE_ITEM:
    case ePacketType::PAKCS_APPRAISAL_REQ:
    case ePacketType::PAKCS_RIDE_REQUEST:
    case ePacketType::PAKCS_USE_ITEM:
    case ePacketType::PAKCS_STAT_ADD_REQ:
      return true;
    default:
      return false;
  }
}

// What its stops may still do, grown back at its move speed since the last.
Component::StopAllowance& allowance(Registry& registry, Entity entity, Systems::Clock::time_point now) {
  auto& allowance = registry.get_or_emplace<Component::StopAllowance>(entity, Systems::stop_tolerance, now);
  const auto* values = registry.try_get<Component::ComputedValues>(entity);
  const float speed = values ? values->runSpeed : 0.f;
  const auto seconds = std::chrono::duration<float>(std::max(now - allowance.at, Systems::Clock::duration{0})).count();
  allowance.left = std::min(allowance.left + speed * seconds, Systems::stop_tolerance);
  allowance.at = now;
  return allowance;
}

// Overspent, it owes: what it moved another way is not refilled twice.
void spend(Component::StopAllowance& allowance, float distance) {
  allowance.left = std::max(allowance.left - distance, -Systems::stop_tolerance);
}
}  // namespace

bool Systems::believe_stop(Registry& registry, Entity entity, float x, float y, Clock::time_point now) {
  const auto* pos = registry.try_get<Component::Position>(entity);
  if (!pos) return false;
  const float off_by = std::hypot(x - pos->x, y - pos->y);
  auto& left = allowance(registry, entity, now);
  if (!std::isfinite(off_by) || off_by > left.left) return false;
  spend(left, off_by);
  return true;
}

void Systems::spent_moving(Registry& registry, Entity entity, float distance) {
  if (auto* left = registry.try_get<Component::StopAllowance>(entity)) spend(*left, distance);
}

bool Systems::may_act(Registry& registry, Entity entity, RoseCommon::ePacketType type) {
  using RoseCommon::ePacketType;
  const auto* life = registry.try_get<Component::Life>(entity);
  if (life && life->hp <= 0) {
    switch (type) {
      case ePacketType::PAKCS_MOUSE_CMD:
      case ePacketType::PAKCS_STOP:
      case ePacketType::PAKCS_STOP_MOVING:
      case ePacketType::PAKCS_ATTACK:
      case ePacketType::PAKCS_PICKUP_ITEM_REQ:
      case ePacketType::PAKCS_EQUIP_ITEM:
      case ePacketType::PAKCS_EQUIP_ITEM_RIDE:
      case ePacketType::PAKCS_EQUIP_PROJECTILE:
      case ePacketType::PAKCS_DROP_ITEM:
      case ePacketType::PAKCS_USE_ITEM:
      case ePacketType::PAKCS_TELEPORT_REQ:
      case ePacketType::PAKCS_STAT_ADD_REQ:
      case ePacketType::PAKCS_TOGGLE_MOVE:
      case ePacketType::PAKCS_SET_ANIMATION:
      case ePacketType::PAKCS_CRAFT_ENHANCE_REQ:
        return false;
      default:
        break;
    }
  }
  // While a skill is being cast, nothing else is done (__BLOCK_WHEN_SKILL);
  // a walk, an attack or a stop calls off one not started yet.
  const bool commands = type == ePacketType::PAKCS_MOUSE_CMD || type == ePacketType::PAKCS_ATTACK ||
                        type == ePacketType::PAKCS_STOP;
  if (Casting::is_casting(registry, entity) &&
      (commands || type == ePacketType::PAKCS_TOGGLE_MOVE || type == ePacketType::PAKCS_SKILL_CAST_SELF ||
       type == ePacketType::PAKCS_SKILL_CAST_TARGET || type == ePacketType::PAKCS_SKILL_CAST_POSITION)) {
    return false;
  }
  if (commands && Casting::is_pending(registry, entity)) registry.remove<Component::Casting>(entity);
  // Asleep or fainted, it does nothing (IsIgnoreSTATUS); a shop's owner
  // stands at it the same way.
  if ((Control::is_stopped(registry, entity) || registry.all_of<Component::Shop>(entity)) && ignored_when_stopped(type)) {
    return false;
  }
  auto* values = registry.try_get<Component::ComputedValues>(entity);
  const bool moves = type == ePacketType::PAKCS_MOUSE_CMD || type == ePacketType::PAKCS_ATTACK ||
                     type == ePacketType::PAKCS_PICKUP_ITEM_REQ;
  if (moves && values && values->moveMode == RoseCommon::MoveMode::SITTING) {
    values->moveMode = values->runSpeed <= RoseCommon::WALK_SPEED ? RoseCommon::MoveMode::WALK : RoseCommon::MoveMode::RUN;
    values->command = RoseCommon::Command::STOP;
  }
  return true;
}
