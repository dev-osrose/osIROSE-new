#pragma once

#include "entity.h"

// Quest rewards 10 and 30 (Reward_InitSTATUS, Reward_InitSKILL), which the
// client also does itself after the reply: nothing is sent but the hotbar
// icons of forgotten skills.
namespace QuestResets {
// The race's starting stats back, and the stat points of a character of its
// level; false for a race without a row (init_avatar.json).
bool stats(Registry&, Entity);
// Every skill past the first page forgotten, what each of its levels cost
// back.
bool skills(Registry&, Entity);
}  // namespace QuestResets
