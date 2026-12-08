#pragma once

#include "entity.h"

namespace Chat {
// Whether a GM's mute holds `entity`'s chat now.
bool muted(const Registry& registry, Entity entity);
}  // namespace Chat
