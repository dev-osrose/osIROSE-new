#include "map/party_exp.h"

#include "combat/experience.h"
#include "components/basic_info.h"
#include "components/level.h"
#include "components/party.h"
#include "components/position.h"
#include "entity_system.h"
#include "isc_party_event.h"

#include <algorithm>
#include <cmath>

using RoseCommon::Packet::IscPartyEvent;

std::vector<uint64_t> Party::exp_shares(uint64_t total, uint8_t party_level, uint8_t rule, int average,
                                        const std::vector<int>& levels) {
  const auto pooled = static_cast<int64_t>(total) * (party_level + 101);
  const auto parts = static_cast<int64_t>(levels.size()) * 4 + 1;
  std::vector<uint64_t> shares;
  for (const auto level : levels) {
    const auto share = rule & exp_by_level ? pooled * (level + 35 - average) / parts / 700 : pooled / parts / 20;
    shares.push_back(static_cast<uint64_t>(std::max<int64_t>(share, 0)));
  }
  return shares;
}

bool Party::share_kill(EntitySystem& entitySystem, Entity hitter, Entity monster, uint64_t total) {
  auto& registry = entitySystem.registry();
  const auto* party = registry.try_get<Component::Party>(hitter);
  if (!party) return false;
  const auto& at = registry.get<Component::Position>(monster);
  std::vector<Entity> near;
  std::vector<int> levels;
  bool leader_near = false;
  for (const auto& m : party->members) {
    const auto member = entitySystem.get_entity_from_name(m.name);
    const auto* pos = member == entt::null ? nullptr : registry.try_get<Component::Position>(member);
    if (!pos || !registry.all_of<Component::Level>(member) || pos->map != at.map || std::hypot(pos->x - at.x, pos->y - at.y) >= share_range) continue;
    near.push_back(member);
    levels.push_back(registry.get<Component::Level>(member).level);
    leader_near |= m.char_id == party->leader;
  }
  if (near.size() <= 1) return false;
  const auto shares = exp_shares(total, party->level, party->rule, party->average_level, levels);
  const auto source = registry.get<Component::BasicInfo>(monster).id;
  // The party's own exp, for a kill its leader was near.
  if (leader_near) {
    const auto factors = entitySystem.game_data().party_exp_of(at.map);
    entitySystem.send_to_char_server(
        IscPartyEvent::create(IscPartyEvent::KILL, registry.get<Component::Level>(monster).level, factors.a, factors.b),
        party->leader);
  }
  for (size_t i = 0; i < near.size(); ++i) {
    if (shares[i] > 0) Battle::earn(entitySystem, near[i], shares[i], source);
  }
  return true;
}
