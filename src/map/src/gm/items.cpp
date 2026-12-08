#include "entity_system.h"

#include "components/inventory.h"
#include "components/item.h"
#include "call.h"
#include "items/inventory.h"

#include <spdlog/fmt/fmt.h>

// /item and /zuly.
namespace Gm {
namespace {
constexpr uint8_t new_durability = 70;  // as EntitySystem::create_item gives
}

std::string item(Call& call) {
  if (const auto why = arguments(call, 2, 6)) return *why;
  // Each argument's value, or the first that is wrong.
  std::optional<std::string> why;
  const auto arg = [&]<typename T>(size_t at, T otherwise, std::string_view what, std::string_view valid) {
    if (at >= call.args.size()) return otherwise;
    const auto value = number<T>(call.args[at]);
    if (!value && !why) why = invalid(call, call.args[at], what, valid);
    return value.value_or(otherwise);
  };
  const auto id = arg(0, uint16_t{0}, "item id", "a whole number, 0-65535");
  const auto type = arg(1, uint8_t{0}, "item type", "a whole number, 1-14");
  const auto amount = arg(2, uint32_t{1}, "amount", "a whole number");
  const auto refine = arg(3, uint8_t{0}, "refine", "a whole number, 0-9");
  const auto durability = arg(4, new_durability, "durability", "a whole number, 40-120");
  const auto socket = arg(5, uint8_t{0}, "socket", "1 or 0");
  if (why) return *why;
  const auto made = call.es.create_item(type, id, amount, refine, durability, socket);
  if (made == entt::null) return fmt::format("No item {} of type {}", id, type);
  call.es.registry().get<Component::Item>(made).isAppraised = true;
  if (Items::add_item(call.es, call.gm, made) == Items::ReturnValue::NO_SPACE) {
    call.es.delete_entity(made);
    return "Not enough space left in your inventory";
  }
  return fmt::format("Item ({}, {}) added", id, type);
}

std::string zuly(Call& call) {
  if (const auto why = arguments(call, 1, 1)) return *why;
  const auto amount = number<int64_t>(call.args[0]);
  if (!amount) return invalid(call, call.args[0], "amount", "a whole number, negative to take");
  if (!Items::add_zuly(call.es, call.gm, *amount)) return "Not that much zuly to take";
  return fmt::format("Zuly: {}", call.es.registry().get<Component::Inventory>(call.gm).zuly);
}

}  // namespace Gm
