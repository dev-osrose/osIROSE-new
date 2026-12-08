#pragma once

#include "entity.h"

#include <array>
#include <chrono>
#include <cstdint>
#include <optional>
#include <string>

namespace Component {
// The account a character belongs to.
struct Account {
  uint32_t id = 0;
};

// The account's bank, held by this character since it first asked for it
// (no other character of the account may hold it meanwhile), and open once
// its password, if it has one, was given. Slots 0-119 are the bank's own,
// 120-159 its extra tab.
struct Bank {
  static constexpr size_t slots = 160;
  Bank() { items.fill(entt::null); }

  int64_t money = 0;
  std::optional<std::string> password;  // its hash, never the password
  std::array<Entity, slots> items;
  bool open = false;
  uint8_t wrong = 0;  // wrong passwords in a row
  std::chrono::steady_clock::time_point retry_at{};    // none tried before then
  std::chrono::steady_clock::time_point changed_at{};  // the password's last change
};
}  // namespace Component
