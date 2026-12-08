#pragma once

#include <utility>
#include "entity.h"
#include "cli_attack.h"
#include "cli_hp_req.h"

class EntitySystem;

namespace Combat {
  void attack(EntitySystem&, Entity, const RoseCommon::Packet::CliAttack&);
  void hp_request(EntitySystem&, Entity, const RoseCommon::Packet::CliHpReq&);

  void update(EntitySystem&, Entity, uint32_t dt);
  void updateStats(EntitySystem&, Entity);

  std::pair<float, float> get_range_position(const EntitySystem& entitySystem, Entity character, Entity target, float range = 100);
  // In cm.
  float get_range_to(const EntitySystem& entitySystem, Entity character, Entity target);

}
