#include "rules.h"

#include "components/basic_info.h"
#include "components/brain.h"
#include "components/casting.h"
#include "components/destination.h"
#include "components/position.h"
#include "components/target.h"
#include "outbox.h"
#include "pk.h"
#include "skills/casting.h"
#include "skills/monster_cast.h"
#include "skills/summon_life.h"
#include "systems/call_in.h"
#include "teams.h"

#include "srv_set_animation.h"
#include "srv_stop.h"

#include <algorithm>

// Carrying out a rule's actions (the original's AI_Action.cpp).
namespace Systems::Ai {
namespace {
using ::Ai::Action;

// AI variables stay within this.
constexpr int32_t max_var = 500;

uint16_t object_id(const Registry& registry, Entity me) { return registry.get<Component::BasicInfo>(me).id; }

// SetCMD_STOP: stops where it is, and everyone in view sees it.
void halt(Registry& registry, Entity me) {
  registry.remove<Component::Destination, Component::Target>(me);
  const auto& pos = registry.get<Component::Position>(me);
  registry.ctx<Outbox>().send(Outbox::To::Nearby, me,
                              RoseCommon::Packet::SrvStop::create(object_id(registry, me), pos.x, pos.y, 0));
}

void set_var(Registry& registry, Entity me, const Action& a) {
  auto& vars = registry.get<Component::Brain>(me).vars;
  if (a.variable >= vars.size()) return;
  auto& var = vars[a.variable];
  switch (a.operation) {
    case ::Ai::Operation::Set: var = a.value; break;
    case ::Ai::Operation::Add: var += a.value; break;
    case ::Ai::Operation::Minus: var -= a.value; break;
  }
  var = std::clamp(var, 0, max_var);
}

// F_AIACT24 (PerformSkill): on itself, its attack target, or the character
// the conditions found; none there, nothing.
void perform_skill(Registry& registry, Entity me, const Action& a, const Scene& scene) {
  const auto target = a.skill_target == ::Ai::SkillTarget::Self     ? me
                      : a.skill_target == ::Ai::SkillTarget::Target ? target_of(registry, me)
                                                                    : scene.found;
  if (target != entt::null) MonsterCast::perform(registry, me, target, a.skill, a.motion, scene.now);
}

// AIACT29: runs to its owner's spot less a fifth of the distance between
// them, on each axis.
void move_near_owner(Registry& registry, Entity me) {
  const auto owner = owner_of(registry, me);
  if (owner == entt::null) return;
  const auto& there = registry.get<Component::Position>(owner);
  const auto short_of = 0.2f * distance(registry, me, owner).value_or(0);
  go(registry, me, there.x - short_of, there.y - short_of, true);
}

// AIACT31: attacks what its owner attacks, unless that is an ally.
void attack_owners_target(Registry& registry, Entity me) {
  const auto owner = owner_of(registry, me);
  const auto target = owner != entt::null ? target_of(registry, owner) : entt::null;
  if (target != entt::null && !Teams::allied(registry, me, target)) charge(registry, me, target);
}

// A monster called in from the dying comes this much later (m_MobCALLED).
constexpr auto dead_call_delay = std::chrono::seconds(3);

// F_AIACT10, 20, 36, 37 (Create_PET): one of NPC row `value` at
// center − range + RANDOM(2 × range) on each axis around itself, the one
// that hit it or what it attacks (none there: nothing); its master the
// caller with `more`. From the Dead pattern it comes 3 seconds later,
// without one.
void call_monster(Registry& registry, Entity me, const Action& a, const Scene& scene, const Battle::Roll& roll) {
  using ::Ai::Around;
  const auto center = a.around == Around::Self       ? me
                      : a.around == Around::Attacker ? scene.other
                                                     : target_of(registry, me);
  if (center == entt::null || !registry.valid(center)) return;
  const auto* at = registry.try_get<Component::Position>(center);
  if (!at) return;
  const auto range = std::max(a.distance, 0);
  const auto offset = [&] { return range == 0 ? 0.f : static_cast<float>(roll(2 * range) - 1 - range); };
  const float x = at->x + offset();
  const auto caller = a.more && !scene.dying ? me : entt::null;
  const auto due = scene.dying ? scene.now + dead_call_delay : scene.now;
  Systems::CallIn::queue(registry, static_cast<uint16_t>(a.value), at->map, x, at->y + offset(), caller, due);
}

void emotion(Registry& registry, Entity me, const Action& a) {
  // The stop bit never makes it in (the original's (WORD)BIT_MOTION_STOP_CMD).
  auto packet = RoseCommon::Packet::SrvSetAnimation::create();
  packet.set_id(static_cast<uint16_t>(a.value)).set_value(0).set_object_id(object_id(registry, me));
  registry.ctx<Outbox>().send(Outbox::To::Nearby, me, std::move(packet));
}
// Whether a command (a move, an attack, a stop, a skill) goes through: not
// while a skill is cast; one asked for and not started is called off.
bool commanded(Registry& registry, Entity me, const Action& action) {
  using T = Action::Type;
  if (action.type == T::SetAIVariable || action.type == T::PerformEmotion || action.type == T::SetPlayerKillFlag ||
      action.type == T::CommitSuicide || action.type == T::GiveItemToOwner || action.type == T::SpawnMonster ||
      action.type == T::SpawnMonsterWithMasterType || action.type == T::SpawnMonsterAtPosition ||
      action.type == T::SpawnMonsterAtPositionWithMasterType || action.type == T::Other) {
    return true;
  }
  if (Casting::is_casting(registry, me)) return false;
  if (Casting::is_pending(registry, me)) registry.remove<Component::Casting>(me);
  return true;
}
}  // namespace

void act(Registry& registry, Entity me, const Action& action, const Scene& scene, const Battle::Roll& roll) {
  if (!commanded(registry, me, action)) return;
  switch (action.type) {
    case Action::Type::HaltActions: halt(registry, me); break;
    case Action::Type::SetAIVariable: set_var(registry, me, action); break;
    case Action::Type::PerformEmotion: emotion(registry, me, action); break;
    case Action::Type::MoveToRandomPosition:
    case Action::Type::MoveToRandomSpawnLocation:
    case Action::Type::MoveToRandomPositionOfSelectedCharacter:
    case Action::Type::MoveAwayFromTarget:
    case Action::Type::RunAway: move(registry, me, action, scene, roll); break;
    case Action::Type::AttackNearestCharacter:
    case Action::Type::AttackSelectedCharacter:
    case Action::Type::AttackTargetCharacter:
    case Action::Type::MoveToNearbyCharacterByAbility:
    case Action::Type::AttackTargetUsingAlliedMonsters:
    case Action::Type::AttackTargetUsingNumberOfMonsters: attack(registry, me, action, scene); break;
    case Action::Type::SetPlayerKillFlag: {
      const auto own = registry.get<Component::Position>(me).map;
      Pk::set(registry, action.value == 0 ? own : static_cast<uint16_t>(action.value), action.more);
      break;
    }
    case Action::Type::PerformSkill: perform_skill(registry, me, action, scene); break;
    case Action::Type::MoveNearOwner: move_near_owner(registry, me); break;
    case Action::Type::AttackOwnerIfNotAlly: attack_owners_target(registry, me); break;
    case Action::Type::SpawnMonster:
    case Action::Type::SpawnMonsterWithMasterType:
    case Action::Type::SpawnMonsterAtPosition:
    case Action::Type::SpawnMonsterAtPositionWithMasterType: call_monster(registry, me, action, scene, roll); break;
    case Action::Type::CommitSuicide: Summon::die_by_own_hand(registry, me); break;
    case Action::Type::GiveItemToOwner: Summon::give_owner(registry, me, action.value, action.count); break;
    case Action::Type::Other: break;
  }
}

}  // namespace Systems::Ai
