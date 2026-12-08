#include "entity_system.h"

#include "components/basic_info.h"
#include "components/client.h"
#include "components/combat.h"
#include "components/destination.h"
#include "components/invincible.h"
#include "components/life.h"
#include "components/magic.h"
#include "components/target.h"
#include "dataconsts.h"
#include "call.h"
#include "outbox.h"
#include "srv_damage.h"
#include "srv_set_hp_and_mp.h"

#include <spdlog/fmt/fmt.h>

// /die, /heal and /invincible.
namespace Gm {

std::string die(Call& call) {
  if (const auto why = arguments(call, 0, 0)) return *why;
  auto& registry = call.es.registry();
  auto& life = registry.get<Component::Life>(call.gm);
  if (life.hp <= 0) return "You are dead already";
  const auto damage = static_cast<uint32_t>(life.hp);
  life.hp = 0;
  registry.remove<Component::Combat, Component::Target, Component::Destination>(call.gm);
  // Killed by no one: the client plays the death as any other, and no
  // monster took experience.
  registry.ctx<Outbox>().send(Outbox::To::Nearby, call.gm,
                              RoseCommon::Packet::SrvDamage::create(0, registry.get<Component::BasicInfo>(call.gm).id,
                                                                    damage, RoseCommon::DAMAGE_ACTION_DEAD));
  return "You died";
}

std::string heal(Call& call) {
  if (const auto why = arguments(call, 0, 1)) return *why;
  auto& registry = call.es.registry();
  const auto who = player(call, call.args.empty() ? nullptr : &call.args[0], "/heal");
  if (!who) return who.error;
  const auto target = who.entity;
  const auto& info = registry.get<Component::BasicInfo>(target);
  auto& life = registry.get<Component::Life>(target);
  if (life.hp <= 0) return info.name + " is dead: a heal raises nobody";
  life.hp = life.maxHp;
  auto& magic = registry.get<Component::Magic>(target);
  magic.mp = magic.maxMp;
  registry.ctx<Outbox>().send(Outbox::To::Entity, target,
                              RoseCommon::Packet::SrvSetHpAndMp::create(info.id, life.hp, magic.mp));
  return fmt::format("Healed {}: HP {}, MP {}", info.name, life.hp, magic.mp);
}

std::string invincible(Call& call) {
  auto& registry = call.es.registry();
  bool on = !registry.all_of<Component::Invincible>(call.gm);
  if (const auto why = arguments(call, 0, 1)) return *why;
  if (call.args.size() == 1) {
    if (call.args[0] != "on" && call.args[0] != "off") return wrong(call, "'" + call.args[0] + "' is not on or off");
    on = call.args[0] == "on";
  }
  if (!on) {
    registry.remove<Component::Invincible>(call.gm);
    return "Invincible: off";
  }
  registry.emplace_or_replace<Component::Invincible>(call.gm);
  return "Invincible: on, until you say off or leave this map";
}

}  // namespace Gm
