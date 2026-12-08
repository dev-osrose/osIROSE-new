#pragma once

#include "components/quests.h"
#include "entity.h"

#include <cstdint>
#include <optional>
#include <utility>

class EntitySystem;

// Items quests give and take: in the bag, or a quest's own (type 13).
namespace QuestItems {
inline constexpr uint8_t quest_item = 13;

// An item code (type * 1000 + id) as its type and id; none for no type.
std::optional<std::pair<uint8_t, uint16_t>> split(int32_t code);

// `count` more of quest item `id` in `quest` (a new stack in its first free
// place); none when it has no room.
void quest_add(Component::Quest& quest, uint16_t id, uint32_t count);
// `count` fewer (the stack goes when no more are left); false without any.
bool quest_take(Component::Quest& quest, uint16_t id, uint32_t count);

// `count` fewer of an item in the bag (the client takes it itself); false
// without one.
bool take(EntitySystem&, Entity, uint8_t type, uint16_t id, uint32_t count);
// `count` of an item into the bag, the client told (PAKWC_QUEST_REWARD_ITEM);
// false for an unknown item or no room.
bool give(EntitySystem&, Entity, uint8_t type, uint16_t id, uint32_t count);
}  // namespace QuestItems
