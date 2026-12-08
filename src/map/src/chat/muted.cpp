#include "chat/muted.h"

#include "components/muted.h"

bool Chat::muted(const Registry& registry, Entity entity) {
  const auto* mute = registry.try_get<Component::Muted>(entity);
  return mute && mute->until > std::chrono::system_clock::now();
}
