#pragma once

#include "components/item.h"
#include "entity.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace Component {
// A player's open personal shop: what it sells, from its own bag, and what
// it wants, each at its price.
struct Shop {
  // What of the item in bag slot `slot` is for sale, the item as it was
  // listed.
  struct Sale {
    size_t slot = 0;
    Entity item = entt::null;
    Item listed{};
    uint32_t count = 0;
    uint32_t price = 0;
  };
  // Wanted, by wishlist slot: so many of an item at least this good.
  struct Want {
    uint8_t wish_slot = 0;
    uint8_t type = 0;
    uint16_t id = 0;
    bool stacks = false;
    Item least{};
    uint32_t count = 0;
    uint32_t price = 0;
  };

  std::string title;
  int16_t skin = 0;
  std::vector<std::optional<Sale>> sales;  // by shop slot; none once gone
  std::vector<Want> wants;
  uint64_t opened = 0;  // which opening: deals are only on the list last seen
};

// On a customer: the shop opening whose list it was last sent.
struct ShopSeen {
  Entity owner = entt::null;
  uint64_t opened = 0;
};
}  // namespace Component
