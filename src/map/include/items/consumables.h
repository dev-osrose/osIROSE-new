#pragma once

#include "components/potions.h"
#include "entity.h"

#include "cli_use_item.h"

#include <chrono>
#include <optional>

class EntitySystem;

// Using consumables (classUSER::Use_InventoryITEM) and the potions that give
// over time (CObjCHAR::Proc_IngSTATUS).
namespace Items {
using Clock = std::chrono::steady_clock;

// A potion giving `total` at `per_second`; none for nothing to give.
std::optional<Component::Potion> potion(uint16_t status, int32_t total, int32_t per_second);
// Whether a potion of `status` may take `going`'s place (IsEnableApplayITEM):
// a state that allows it and is not lower.
bool yields_to(const Component::Potion& going, uint16_t status, bool can_duplicate);
// Advances `potion` by `elapsed_ms`: what it gives now.
int32_t step(Component::Potion& potion, uint32_t elapsed_ms);
bool done(const Component::Potion& potion);

// Uses the consumable in bag slot `slot`, if it may: false and nothing
// changed or sent if not. `target`: the object a target scroll is read on.
bool use_item(EntitySystem&, Entity, size_t slot, Clock::time_point now, std::optional<uint16_t> target = {});
void use_item_packet(EntitySystem&, Entity, const RoseCommon::Packet::CliUseItem&);

// Lets every potion going give what is due for `elapsed_ms`; one that has
// given all, or whose drinker is full or dead, ends (PAKWC_CLEAR_STATUS).
void brew(Registry&, uint32_t elapsed_ms);
}  // namespace Items
