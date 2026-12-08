#include "items/consumables.h"

#include "components/basic_info.h"
#include "components/life.h"
#include "components/magic.h"
#include "components/states.h"
#include "outbox.h"
#include "skills/effects.h"
#include "srv_clear_status.h"

#include <algorithm>
#include <vector>

namespace Items {
namespace {
using RoseCommon::Packet::SrvClearStatus;

// The state bits of the HP and MP potions (FLAG_ING_HP, FLAG_ING_MP).
constexpr uint32_t hp_flag = 0x1;
constexpr uint32_t mp_flag = 0x2;

uint32_t flags(const Component::Potions& potions) {
  return (potions.hp ? hp_flag : 0) | (potions.mp ? mp_flag : 0);
}

// Gives what `potion` has due to `value`, up to `most`; the potion ends once
// it has given all or `value` is full.
void give(std::optional<Component::Potion>& potion, int32_t& value, int32_t most, uint32_t elapsed_ms) {
  if (!potion) return;
  const auto room = most - value;
  const auto gave = step(*potion, elapsed_ms);
  value = std::min(value + gave, most);
  if (done(*potion) || gave >= room) potion.reset();
}

int16_t as_short(int32_t value) { return static_cast<int16_t>(std::clamp<int32_t>(value, 0, INT16_MAX)); }
}  // namespace

std::optional<Component::Potion> potion(uint16_t status, int32_t total, int32_t per_second) {
  if (total <= 0 || per_second <= 0) return std::nullopt;
  Component::Potion made;
  made.status = status;
  made.total = total;
  made.length_ms = std::max<uint32_t>(1, static_cast<uint32_t>(1000ll * total / per_second));
  return made;
}

bool yields_to(const Component::Potion& going, uint16_t status, bool can_duplicate) {
  return can_duplicate && status >= going.status;
}

int32_t step(Component::Potion& potion, uint32_t elapsed_ms) {
  potion.elapsed_ms += elapsed_ms;
  const auto due = static_cast<int32_t>(
      std::min<int64_t>(static_cast<int64_t>(potion.elapsed_ms) * potion.total / potion.length_ms, potion.total));
  const auto now = due - potion.given;
  potion.given = due;
  return now;
}

bool done(const Component::Potion& potion) { return potion.given >= potion.total; }

void brew(Registry& registry, uint32_t elapsed_ms) {
  auto& outbox = registry.ctx<Outbox>();
  std::vector<Entity> ended;
  registry.view<Component::Potions, Component::Life, Component::Magic>().each(
      [&](auto entity, auto& potions, auto& life, auto& magic) {
        const auto before = flags(potions);
        // The dead drink nothing.
        if (life.hp <= 0) {
          ended.push_back(entity);
          return;
        }
        give(potions.hp, life.hp, life.maxHp, elapsed_ms);
        give(potions.mp, magic.mp, magic.maxMp, elapsed_ms);
        const auto after = flags(potions);
        // A potion that ends goes as a state does: with the HP or MP now,
        // so the client sets its count right.
        if (const auto cleared = before & ~after) {
          const auto* states = registry.try_get<Component::States>(entity);
          auto packet = SrvClearStatus::create(registry.get<Component::BasicInfo>(entity).id,
                                               (states ? Effects::flags(*states) : 0) | after);
          if (cleared & hp_flag) packet.add_values(as_short(life.hp));
          if (cleared & mp_flag) packet.add_values(as_short(magic.mp));
          outbox.send(Outbox::To::Nearby, entity, std::move(packet));
        }
        if (!after) ended.push_back(entity);
      });
  for (const auto entity : ended) registry.remove<Component::Potions>(entity);
}
}  // namespace Items
