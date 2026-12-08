#pragma once

#include "components/item.h"
#include "components/wishlist.h"
#include "entity.h"

#include <sqlpp23/mysql/mysql.h>

#include <cstddef>
#include <cstdint>
#include <vector>

// The wishlist in the database: `inventory` rows of storage type
// `wishlist`, one per set slot.
namespace Items {
struct Wish {
  size_t slot = 0;
  uint8_t type = 0;
  uint16_t id = 0;
  Component::Item item{};
};
// The wishes of `wishlist`, by slot.
std::vector<Wish> wishes(const Registry&, const Component::Wishlist&);
// Replaces the character's wishlist rows with `wishes`.
void save_wishlist(sqlpp::mysql::connection&, uint32_t character, const std::vector<Wish>&);
}  // namespace Items
