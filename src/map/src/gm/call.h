#pragma once

#include "entity.h"
#include "isc_gm.h"

#include <charconv>
#include <cstdint>
#include <optional>
#include <string_view>
#include <string>
#include <vector>

class EntitySystem;

// What a command's handler gets, and the helpers they share.
namespace Gm {

constexpr float units_per_metre = 100.f;

struct Call {
  EntitySystem& es;
  Entity gm;
  uint16_t level;                 // the GM's
  std::string_view command;       // its name, "/tp" for "/teleport"
  std::vector<std::string> args;  // the words after the command
  std::string rest;               // the text after the command
};

// The handlers, by area; each returns its answer.
std::string help(Call&);
std::string position(Call&);
std::string item(Call&);
std::string zuly(Call&);
std::string teleport(Call&);
std::string broadcast(Call&);
std::string whisper(Call&);
std::string die(Call&);
std::string heal(Call&);
std::string invincible(Call&);
std::string monsters(Call&);
std::string killall(Call&);
std::string regen(Call&);
std::string set(Call&);
std::string exp(Call&);
std::string level(Call&);
std::string skill(Call&);
std::string kick(Call&);
std::string mute(Call&);
std::string unmute(Call&);
std::string go_to(Call&);
std::string summon(Call&);

// Asks the player `name` for `request` (its action and numbers; the GM's
// name and level are filled in): done here when the player is on this map,
// with the answer, else sent to the other maps, with "Looking for".
std::string ask(Call& call, const std::string& name, RoseCommon::Packet::IscGm request);

// The levels in force on `entitySystem`'s map.
class Levels;
const Levels& levels(EntitySystem& entitySystem);

// The answer to a wrong use of the command: `problem`, then its usage.
std::string wrong(const Call& call, const std::string& problem);

// A wrong use, if the command has fewer than `min` or more than `max` words.
std::optional<std::string> arguments(const Call& call, size_t min, size_t max);

// A wrong use: `text` is no valid `what`, which `valid` describes.
std::string invalid(const Call& call, const std::string& text, std::string_view what, std::string_view valid);

// `text` as a whole number or float of type T, nothing for anything else.
template <typename T>
std::optional<T> number(const std::string& text) {
  T value{};
  const auto end = text.data() + text.size();
  const auto [at, error] = std::from_chars(text.data(), end, value);
  if (error != std::errc{} || at != end) return std::nullopt;
  return value;
}

// The player a command acts on: the GM, or the one on this map called
// `*name` (nullptr: the GM), which takes `command`'s "other" level, if it
// has one, and is never one above the GM's.
struct Target {
  Entity entity = entt::null;
  std::string name;
  std::string error;
  explicit operator bool() const { return entity != entt::null; }
};
Target player(const Call& call, const std::string* name, std::string_view command);

// Whether `name` is the GM's own.
bool is_me(const Call& call, const std::string& name);

// Why `target` is out of the GM's reach (its account level is above the
// GM's), or nothing.
std::optional<std::string> above(const Call& call, Entity target);

}  // namespace Gm
