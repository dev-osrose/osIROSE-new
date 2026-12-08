#include "skills/state_system.h"

#include "combat/battle_stats.h"
#include "combat/speed.h"
#include "components/basic_info.h"
#include "components/client.h"
#include "components/life.h"
#include "components/magic.h"
#include "outbox.h"

#include "srv_clear_status.h"

#include <algorithm>
#include <limits>

namespace Effects {
namespace {
constexpr uint16_t hp_over_time = 1, mp_over_time = 2;  // the potion kinds, told with the HP or MP now

int16_t as_short(int32_t value) {
  return static_cast<int16_t>(std::clamp<int32_t>(value, 0, std::numeric_limits<int16_t>::max()));
}
}  // namespace

void expire_all(Registry& registry, Clock::time_point now) {
  std::vector<Entity> players;
  registry.view<Component::States, Component::BasicInfo>().each(
      [&](Entity entity, Component::States& states, const Component::BasicInfo& info) {
        if (states.by_kind.empty()) return;
        const auto before = flags(states);
        if (expire(states, now).empty()) return;
        const auto after = flags(states);
        const auto cleared = before & ~after;
        auto packet = RoseCommon::Packet::SrvClearStatus::create(info.id, after);
        if (cleared & flag(hp_over_time)) {
          if (const auto* life = registry.try_get<Component::Life>(entity)) packet.add_values(as_short(life->hp));
        }
        if (cleared & flag(mp_over_time)) {
          if (const auto* magic = registry.try_get<Component::Magic>(entity)) packet.add_values(as_short(magic->mp));
        }
        registry.ctx<Outbox>().send(Outbox::To::Nearby, entity, std::move(packet));
        if (registry.all_of<Component::Client>(entity)) players.push_back(entity);
      });
  for (const auto entity : players) stats_changed(registry, entity);
}

void stats_changed(Registry& registry, Entity entity) {
  if (!registry.all_of<Component::Client>(entity)) return;  // a monster's states act on its stats directly
  Battle::refresh(registry, entity);
  Battle::show_speeds(registry, entity);
}
}  // namespace Effects
