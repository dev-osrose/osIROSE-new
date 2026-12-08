#include "combat/combat.h"
#include <algorithm>

#include "dataconsts.h"
#include "entity_system.h"
#include "items/inventory.h"
#include "logconsole.h"
#include "random.h"

#include "srv_attack.h"
#include "srv_damage.h"
#include "srv_hp_reply.h"
#include "srv_mouse_cmd.h"
#include "srv_set_hp_and_mp.h"
#include "srv_stop.h"
#include "outbox.h"

#include "components/basic_info.h"
#include "components/combat.h"
#include "components/computed_values.h"
#include "components/destination.h"
#include "components/level.h"
#include "components/life.h"
#include "components/lua.h"
#include "components/magic.h"
#include "components/mob.h"
#include "components/npc.h"
#include "components/player_spawn.h"
#include "components/position.h"
#include "components/skills.h"
#include "components/stamina.h"
#include "components/stats.h"
#include "components/swing.h"
#include "components/target.h"

#include "combat/battle_stats.h"
#include "combat/damage.h"
#include "combat/death.h"
#include "components/invincible.h"
#include "combat/experience.h"
#include "skills/summon_life.h"
#include "combat/swing.h"
#include "combat/weight.h"
#include "components/client.h"
#include "riding/ride.h"
#include "riding/riding.h"
#include "items/ammo.h"
#include "riding/two_seats.h"
#include "items/loot.h"
#include "items/repair.h"
#include "components/casting.h"
#include "skills/control.h"
#include "skills/effects.h"
#include "srv_skill_damage.h"
#include "quests/world.h"
#include "systems/ai.h"
#include "teams.h"

#include <cmath>

using namespace RoseCommon;

namespace {
// A monster's Lua hooks, if it has them (made without Lua in tests).
std::shared_ptr<NpcLuaApi> lua_of(EntitySystem& entitySystem, Entity entity) {
  const auto* lua = entitySystem.try_get_component<Component::NpcLua>(entity);
  return lua ? lua->api.lock() : nullptr;
}
}  // namespace
using namespace RoseCommon::Packet;

namespace {
// A weapon or area skill's damage (PAKWC_SKILL_DAMAGE), with the states
// that came with it and the kill's drop if any.
SrvSkillDamage skill_damage(const EntitySystem& es, const Component::tDamage& attack, uint16_t target,
                            const std::optional<SrvDamage::DroppedItem>& drop) {
  auto shown = SrvSkillDamage::create(target, static_cast<uint16_t>(attack.attacker_), attack.skill_,
                                      attack.effect_int_, attack.effect_, static_cast<uint32_t>(attack.value_),
                                      attack.action_);
  if (drop) {
    SrvSkillDamage::SkillDroppedItem item;
    item.set_x(drop->get_x());
    item.set_y(drop->get_y());
    item.set_item(es.item_to_item<SrvSkillDamage>(es.get_entity_from_id(drop->get_id())));
    item.set_id(drop->get_id());
    item.set_ownerId(drop->get_ownerId());
    shown.add_drop(item);
  }
  return shown;
}
}  // namespace

void Combat::hp_request(EntitySystem& entitySystem, Entity entity, const CliHpReq& packet) {
  auto logger = Core::CLog::GetLogger(Core::log_type::GENERAL).lock();
  // Only what is in view and has health (not a drop on the ground).
  const Entity t = entitySystem.get_entity_in_view(entity, packet.get_targetId());
  if (const auto* life = entitySystem.try_get_component<Component::Life>(t)) {
    entitySystem.registry().ctx<Outbox>().send(Outbox::To::Entity, entity, SrvHpReply::create(packet.get_targetId(), life->hp));
  }
}

std::pair<float, float> Combat::get_range_position(const EntitySystem& entitySystem, Entity character, Entity target,
                                                   float range) {
  auto logger = Core::CLog::GetLogger(Core::log_type::GENERAL).lock();
  const auto& char_pos = entitySystem.get_component<Component::Position>(character);
  const auto& target_pos = entitySystem.get_component<Component::Position>(target);
  std::pair<float, float> vector{char_pos.x - target_pos.x, char_pos.y - target_pos.y};
  const float length = std::sqrt(vector.first * vector.first + vector.second * vector.second);

  if (length <= range) {
    logger->debug("within range, returning x,y {},{}", char_pos.x, char_pos.y);
    return {char_pos.x, char_pos.y};
  }

  vector.first /= length;
  vector.second /= length;
  logger->debug("out of range, returning x,y {},{}", (vector.first * range) + target_pos.x,
                (vector.second * range) + target_pos.y);
  return {(vector.first * range) + target_pos.x, (vector.second * range) + target_pos.y};
}

float Combat::get_range_to(const EntitySystem& entitySystem, Entity character, Entity target) {
  const auto& char_pos = entitySystem.get_component<Component::Position>(character);
  const auto& target_pos = entitySystem.get_component<Component::Position>(target);

  const float dx = char_pos.x - target_pos.x;
  const float dy = char_pos.y - target_pos.y;

  return std::sqrt(dx * dx + dy * dy);
}

namespace {
// An attack not taken: the attacker stands where the server has it (its
// client may have started the swing at the click), as the original answered
// a target it did not know. Whoever saw it attack or walk sees the stop.
void refuse_attack(EntitySystem& entitySystem, Entity entity) {
  const bool attacked = entitySystem.has_component<Component::Target>(entity);
  const bool walked = entitySystem.has_component<Component::Destination>(entity);
  entitySystem.remove_component<Component::Target>(entity);
  entitySystem.remove_component<Component::Destination>(entity);
  const auto& basicInfo = entitySystem.get_component<Component::BasicInfo>(entity);
  const auto& pos = entitySystem.get_component<Component::Position>(entity);
  entitySystem.registry().ctx<Outbox>().send(attacked || walked ? Outbox::To::Nearby : Outbox::To::Entity, entity,
                                             SrvStop::create(basicInfo.id, pos.x, pos.y, 0));
}

// A player attacking goes after its target wherever it went, and stands to
// swing once in reach (the original's ProcCMD_ATTACK and Goto_TARGET), as
// its client does by itself: nothing is sent. Monsters chase in
// Systems::Ai::chase.
void follow(EntitySystem& entitySystem, Entity entity, Entity target, bool in_reach) {
  if (in_reach) {
    entitySystem.remove_component<Component::Destination>(entity);
    return;
  }
  const auto& pos = entitySystem.get_component<Component::Position>(entity);
  const auto& to = entitySystem.get_component<Component::Position>(target);
  const float reach = entitySystem.get_component<Component::ComputedValues>(entity).attackRange - 0.1f;
  const float dx = pos.x - to.x, dy = pos.y - to.y;
  const float gap = std::hypot(dx, dy);
  entitySystem.registry().emplace_or_replace<Component::Destination>(
      entity, to.x + dx / gap * reach, to.y + dy / gap * reach, int16_t{0},
      static_cast<uint16_t>(std::min(gap - reach, 65535.f)));
}
}  // namespace

void Combat::attack(EntitySystem& entitySystem, Entity entity, const CliAttack& packet) {
  auto logger = Core::CLog::GetLogger(Core::log_type::GENERAL).lock();
  logger->trace("Combat::attack");
  logger->trace("entity {}, target {}", entity, packet.get_targetId());

  const auto& basicInfo = entitySystem.get_component<Component::BasicInfo>(entity);
  const auto& pos = entitySystem.get_component<Component::Position>(entity);
  const auto& values = entitySystem.get_component<Component::ComputedValues>(entity);
  // const auto& stats = entitySystem.get_component<Component::Stats>(entity);

  // Only what can be hit: in view (its client knows of nothing further
  // off), alive (not a drop on the ground), not oneself, and not on its side
  // (checked as skills are); and not when carrying too much, nor from a cart
  // without arms or fuel, nor from a seat in someone else's.
  const auto& registry = entitySystem.registry();
  const Entity t = entitySystem.get_entity_in_view(entity, packet.get_targetId());
  const auto* targetLife = entitySystem.try_get_component<Component::Life>(t);
  if (t == entity || !targetLife || targetLife->hp <= 0 || !Teams::team(registry, t) ||
      Teams::allied(registry, entity, t) || Battle::too_heavy_to_fight(registry, entity) ||
      (Riding::riding(registry, entity) && !Riding::can_fight(registry, entity)) || Riding::passenger(registry, entity)) {
    refuse_attack(entitySystem, entity);
    return;
  }
  auto& target = entitySystem.add_or_replace_component<Component::Target>(entity);
  target.target = t;

  logger->debug("distance to target is {}", get_range_to(entitySystem, entity, t));

  // TODO: Check distance to target, if not in attack range, move into max attack range
  if (get_range_to(entitySystem, entity, t) > values.attackRange) {
    auto& dest = entitySystem.add_or_replace_component<Component::Destination>(entity);
    auto npos = get_range_position(entitySystem, entity, t, values.attackRange - 0.1f);
    dest.x = npos.first;
    dest.y = npos.second;
    dest.z = 0;

    const float dx = pos.x - dest.x;
    const float dy = pos.y - dest.y;
    dest.dist = std::sqrt(dx * dx + dy * dy);

    // auto p = SrvMouseCmd::create(basicInfo.id);
    auto p = SrvAttack::create(basicInfo.id, packet.get_targetId());
    // p.set_targetId(0);
    p.set_x(dest.x);
    p.set_y(dest.y);
    p.set_z(0);
    entitySystem.send_nearby(entity, p);
  } else {
    // This packet acts as an attack and mouse_cmd all in one; we don't want the mouse_cmd portion
    // of it as it can cause some issues with attack animations going off before it should
    auto p = SrvAttack::create(basicInfo.id, packet.get_targetId());
    p.set_x(pos.x);
    p.set_y(pos.y);
    p.set_z(0);
    entitySystem.send_nearby(entity, p);
  }
}

void Combat::updateStats(EntitySystem& entitySystem, Entity entity) {
  Battle::refresh(entitySystem.registry(), entity);
}

void Combat::update(EntitySystem& entitySystem, Entity entity, uint32_t dt) {
  auto logger = Core::CLog::GetLogger(Core::log_type::GENERAL).lock();
  const auto& basicInfo = entitySystem.get_component<Component::BasicInfo>(entity);
  // const auto& pos = entitySystem.get_component<Component::Position>(entity);
  auto& life = entitySystem.get_component<Component::Life>(entity);
  auto& values = entitySystem.get_component<Component::ComputedValues>(entity);

  // TODO:: Update buffs
  // TODO:: Update HP
  values.regenDt += dt;
  if (values.regenDt >= 4000)  // Regen happens every 4 seconds
  {
    values.regenDt = 0;
    int32_t hp = life.hp, mp = 0;
    int stanceModifier = (values.command == RoseCommon::Command::SIT ? 4 : 1);  // This should be if sitting
    if (life.hp > 0 && life.hp < life.maxHp) {
      auto amount = static_cast<int32_t>(std::ceil(life.maxHp * 0.02));
      amount = amount * stanceModifier;
      // TODO: update amount based on equipment values
      // TODO: Take into account HP regen buffs
      life.hp += amount;

      if (life.hp > life.maxHp) life.hp = life.maxHp;

      hp = life.hp;
    }

    if (entitySystem.has_component<Component::Magic>(entity)) {
      auto& magic = entitySystem.get_component<Component::Magic>(entity);
      mp = magic.mp;
      if (magic.mp != magic.maxMp) {
        int32_t amount = (int32_t)std::ceil(magic.maxMp * 0.02);
        amount = amount * stanceModifier;
        // TODO: update amount based on equipment values
        // TODO: Take into account MP regen buffs
        magic.mp += amount;

        if (magic.mp > magic.maxMp) magic.mp = magic.maxMp;

        mp = magic.mp;
      }
    }
    auto p = SrvSetHpAndMp::create(basicInfo.id, hp, mp);
    entitySystem.send_nearby(entity, p);
  }

  // Check if there is damage queued
  if (entitySystem.has_component<Component::Combat>(entity)) {
    auto& queuedDamage = entitySystem.get_component<Component::Combat>(entity);
    // Nothing hurts an invincible GM, or one revived on a PvP map not long ago.
    if (entitySystem.has_component<Component::Invincible>(entity) || Control::is_protected(entitySystem.registry(), entity)) {
      queuedDamage.damage_.clear();
    }
    int32_t adjusted_hp = life.hp;
    uint32_t total_applied_damage = 0;

    for (auto& attack : queuedDamage.damage_) {
      // We waited at least one update before applying damage, apply it now
      Entity attacker = entitySystem.get_entity_from_id(attack.attacker_);
      logger->debug("Applying damage to entity '{}' {}", basicInfo.name, basicInfo.id);

      if (adjusted_hp <= 0) {
        logger->debug("Entity '{}' {} is dead already, not applying damage", basicInfo.name, basicInfo.id);
        // attack.value_ = 0;
        continue;
      }
      // Who hit a monster, for its drop.
      if (entitySystem.has_component<Component::Mob>(entity) && entitySystem.is_valid(attacker) &&
          entitySystem.has_component<Component::Client>(attacker)) {
        Items::record_hit(entitySystem.registry(), entity, attacker, Items::Clock::now());
      }

      if ((adjusted_hp - attack.value_) <= 0) {
        logger->debug("Entity '{}' {} will die from {} damage", basicInfo.name, basicInfo.id, attack.value_);
        total_applied_damage = attack.value_ + adjusted_hp;
        adjusted_hp = 0;
        // TODO: Credit this attacker as the one who killed this entity.
      } else {
        total_applied_damage += attack.value_;
        adjusted_hp -= attack.value_;
      }

      life.hp = adjusted_hp;

      if (adjusted_hp <= 0) {
        // TODO: call the lua onDead callback function for this entity if it's a mob/npc
        logger->debug("killed entity '{}' {}.", basicInfo.name, basicInfo.id);

        if (entitySystem.has_component<Component::Mob>(entity)) {
          if (const auto api = lua_of(entitySystem, entity)) api->on_dead(entity, attacker);
          Systems::Ai::react(entitySystem.registry(), entity, Ai::Event::Dead, attacker, attack.value_,
                             Systems::Ai::Clock::now(), Battle::dice());
        } else {
          Battle::player_killed(entitySystem.registry(), entity, attacker);
          if (entitySystem.is_valid(attacker))
            Systems::Ai::react(entitySystem.registry(), attacker, Ai::Event::Kill, entity, 0, Systems::Ai::Clock::now(),
                               Battle::dice());
        }

        attack.action_ &= ~DAMAGE_ACTION_HIT;
        attack.action_ |= DAMAGE_ACTION_DEAD;
        // The kill's drop shows as the monster dies.
        std::optional<SrvDamage::DroppedItem> drop;
        // A summon's death drops nothing.
        if (entitySystem.has_component<Component::Mob>(entity) && !Summon::is_summon(entitySystem.registry(), entity)) {
          drop = Items::drop_loot(entitySystem, entity, Items::Clock::now(), Battle::dice());
        }
        if (attack.skill_) {
          entitySystem.registry().ctx<Outbox>().send(Outbox::To::Nearby, entity,
                                                     skill_damage(entitySystem, attack, basicInfo.id, drop));
        } else {
          auto p = SrvDamage::create(attack.attacker_, basicInfo.id, attack.value_, attack.action_);
          if (drop) p.add_drop(*drop);
          entitySystem.send_nearby(entity, p);
        }
        // After the death is shown: a monster's death trigger for its
        // killer; a player's death at another's hand, the map's PK triggers.
        if (const auto* mob = entitySystem.try_get_component<Component::Mob>(entity)) {
          if (!Summon::is_summon(entitySystem.registry(), entity)) QuestWorld::npc_died(entitySystem, attacker, mob->id);
        } else {
          QuestWorld::pk_death(entitySystem, attacker, entity);
        }
      } else {
        logger->debug("applied {} damage to entity '{}' {}.", attack.value_, basicInfo.name, basicInfo.id);

        if (entitySystem.has_component<Component::Mob>(entity)) {
          if (const auto api = lua_of(entitySystem, entity)) api->on_damaged(entity, attacker);
          Systems::Ai::damaged(entitySystem.registry(), entity, attacker, attack.value_, Systems::Ai::Clock::now(),
                               Battle::dice());
        }
        // Damage wakes a sleeper.
        Control::wake(entitySystem.registry(), entity);
        // A player hit wears a piece now and then (Save_Damage), a rider a
        // part of its cart.
        if (entitySystem.has_component<Component::Client>(entity)) {
          auto& hit = entitySystem.registry();
          Riding::riding(hit, entity) ? Riding::wear_cart_parts(hit, entity, attack.value_, Battle::dice())
                                      : Items::wear_armour(hit, entity, attack.value_, Battle::dice());
          // A swing or a bolt (no skill shown) meets the damage shield.
          if (!attack.skill_) Control::shield_back(hit, entity, attacker, attack.value_);
        }
        if (attack.skill_) {
          entitySystem.registry().ctx<Outbox>().send(Outbox::To::Nearby, entity,
                                                     skill_damage(entitySystem, attack, basicInfo.id, std::nullopt));
        } else {
          auto p = SrvDamage::create(attack.attacker_, basicInfo.id, attack.value_, attack.action_);
          entitySystem.send_to(entity, p);
          entitySystem.send_to(attacker, p);
        }
      }

      // Add this damage to the combat log (a summon's counts half for its
      // owner)
      const auto logged = Summon::credited(entitySystem.registry(), attacker, attack);
      bool found_log = false;
      for (auto& attack_log : queuedDamage.damage_log_) {
        if (attack_log.attacker_ == logged.attacker_) {
          attack_log.value_ += logged.value_;
          found_log = true;
          break;
        }
      }

      if (!found_log) {
        queuedDamage.damage_log_.push_back(logged);
      }

      // End the loop if our HP is 0
      if (adjusted_hp <= 0) break;

      attack.value_ = 0;
    }
    // life.hp = adjusted_hp;
    queuedDamage.damage_.clear();

    if (life.hp <= 0) {
      if (entitySystem.has_component<Component::Mob>(entity)) {
        const auto* npcLua = entitySystem.try_get_component<Component::NpcLua>(entity);
        const auto data = npcLua ? npcLua->data.lock() : nullptr;
        // A summon's death gives nothing and frees its owner's limit.
        if (Summon::is_summon(entitySystem.registry(), entity)) {
          Summon::gone(entitySystem.registry(), entity);
        } else {
          Battle::share_kill_exp(entitySystem, entity, static_cast<uint16_t>(data ? data->get_give_exp() : 0));
        }

        entitySystem.add_timer(5s, [entity](EntitySystem& entitySystem) { entitySystem.delete_entity(entity); });
      }

      // remove components that we can't have if we are dead!
      entitySystem.remove_component<Component::Combat>(entity);
      entitySystem.remove_component<Component::Target>(entity);
      entitySystem.remove_component<Component::Destination>(entity);
      entitySystem.remove_component<Component::Casting>(entity);  // a cast dies with its caster
    }
  }

  auto& swing = entitySystem.registry().get_or_emplace<Component::Swing>(entity);
  swing.until -= dt;
  swing.on_time -= dt;
  bool ready = false;

  // A target that is gone (logged out, deleted) is dropped.
  if (const auto* target = entitySystem.try_get_component<Component::Target>(entity);
      target && !entitySystem.is_valid(target->target)) {
    entitySystem.remove_component<Component::Target>(entity);
  }

  // Check to see if we have a target component
  if (entitySystem.has_component<Component::Target>(entity)) {
    auto& target = entitySystem.get_component<Component::Target>(entity);

    // Players and monsters hit those not on their side.
    if (Teams::team(entitySystem.registry(), target.target) &&
        !Teams::allied(entitySystem.registry(), entity, target.target)) {
      const auto& targetLife = entitySystem.get_component<Component::Life>(target.target);
      // Are we in attack range?
      // Asleep or fainted, it does nothing.
      if (targetLife.hp > 0 && !Control::is_stopped(entitySystem.registry(), entity)) {
        ready = get_range_to(entitySystem, entity, target.target) <= values.attackRange;
        if (entitySystem.has_component<Component::Client>(entity)) follow(entitySystem, entity, target.target, ready);
        if (ready && swing.until <= 0) {
          const auto period = Battle::swing_period(Battle::attack_motion(entitySystem.registry(), entity), values.atkSpeed);
          const auto next = Battle::next_swing(swing.ready ? std::optional(swing.on_time) : std::nullopt, 0, period);
          swing.until = next.until;
          swing.on_time = next.on_time;

          // A weapon that shoots takes one of its ammunition (Dec_ShotITEM);
          // with none left the swing does nothing.
          if (!Items::use_shots(entitySystem.registry(), entity, 1)) {
            swing.ready = ready;
            return;
          }

          // An attack ends one's disguise and revive protection.
          Control::unmask(entitySystem.registry(), entity);
          Control::end(entitySystem.registry(), entity, Effects::Kind::REVIVE);

          // Put the target into combat
          if (!entitySystem.has_component<Component::Combat>(target.target)) {
            entitySystem.add_component<Component::Combat>(target.target);
          }

          logger->debug("queuing damage to target entity");
          auto& damage = entitySystem.get_component<Component::Combat>(target.target);

          const auto& registry = entitySystem.registry();
          const auto hit = Battle::strike(Battle::fighter(registry, entity), Battle::fighter(registry, target.target),
                                          Battle::dice());
          // A miss is not shown at all.
          if (!hit.missed()) damage.addDamage(basicInfo.id, hit.action, static_cast<int32_t>(hit.damage));
          // A player's weapon wears with each swing (Dec_WeaponLife); from a
          // cart, its arms, and the engine uses fuel.
          if (entitySystem.has_component<Component::Client>(entity)) {
            auto& swung = entitySystem.registry();
            Riding::riding(swung, entity) ? Riding::wear_cart(swung, entity, Battle::dice())
                                          : Items::wear_weapon(swung, entity, Battle::dice());
          }
          logger->debug("{} damage queued", damage.damage_.size());
        }
      } else {
        entitySystem.remove_component<Component::Target>(entity);
      }
    }
  }
  swing.ready = ready;
}

