#pragma once

#include "entity.h"

#include <chrono>
#include <cstdint>
#include <optional>

class EntitySystem;

// Scrolls that cast a skill (USE_ITEM_SKILL_DOING, sub type 313): cast as
// if learned, from no slot (Cooldowns::scroll_slot); a target skill on the
// object the client names. A return scroll (type 18) takes its reader to a
// map of the same planet.
namespace SkillCast {
// Where a return scroll takes its reader.
struct Warp {
  float x = 0, y = 0;
  uint16_t map = 0;
};
struct ScrollRead {
  bool used = false;  // so the scroll goes
  // A return scroll's: done once the scroll is gone, as another map's
  // server loads the character saved.
  std::optional<Warp> warp;
};

// `entity` reads a scroll casting `skill`.
ScrollRead read_scroll(EntitySystem&, Entity, uint16_t skill, std::optional<uint16_t> target,
                       std::chrono::steady_clock::time_point now);
}  // namespace SkillCast
