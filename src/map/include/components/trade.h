#pragma once

#include "components/item.h"
#include "entity.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace Component {
// On a player who asked another to trade, or is trading.
struct Trade {
  // What one slot offers: the item from bag slot `slot` as it was shown,
  // and how many of it; money is no item from no slot.
  struct Offer {
    size_t slot = 0;
    Entity item = entt::null;
    Item shown{};
    uint32_t count = 0;
  };
  // Ten item slots and the money's (MAX_TRADE_ITEM_SLOT).
  static constexpr size_t slots = 11;
  static constexpr size_t money_slot = slots - 1;

  Entity partner = entt::null;
  bool open = false;  // accepted: offers can be made
  bool ready = false;
  bool done = false;
  std::array<std::optional<Offer>, slots> offers{};
};
}  // namespace Component
