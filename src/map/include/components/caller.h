#pragma once

#include "entity.h"

namespace Component {
// The one that called a monster in as its master (m_iCallerMobObjIDX): a
// monster, a summoning player, or a GM's /mon. Its owner while it lives on
// the same map (Get_CALLER).
struct Caller {
  Entity owner = entt::null;
};
}  // namespace Component
