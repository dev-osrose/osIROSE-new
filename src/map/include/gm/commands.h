#pragma once

#include "config.h"
#include "entity.h"
#include "isc_gm.h"

#include <cstdint>
#include <functional>
#include <map>
#include <span>
#include <string>
#include <string_view>
#include <vector>

class EntitySystem;

// GM commands: chat lines starting with `/` from a character whose account
// level (accounts.access) reaches the command's. The answer is a whisper
// from the server. Players are 1, GMs 200 and admins 300; below every
// command's level, a `/` line is dropped, never shown to others.
namespace Gm {

struct Call;

struct Command {
  std::string_view name;
  uint16_t level;                // the account level it needs, by default
  std::string (*run)(Call&);     // its answer; none for an "<command> other" level
  std::string_view group;        // where /help lists it
  std::string_view summary;      // what it does
  std::string_view usage;        // "/set <ability> <value> [name]"
  std::string_view arguments;    // what each means, a line each
  std::string_view examples;     // a line each
};

// Every command, in /help's order, and the levels a command needs to act on
// another player ("/set other").
std::span<const Command> commands();

// The command called `name` (with its `/`), if there is one.
const Command* find(std::string_view name);

// The longest whisper a GM command answers with: the client's chat shows
// "[Whisper]SERVER>" and the text, in a 1024-byte buffer.
constexpr size_t max_line = 200;

// `text` as whispers: a line each, long ones broken at spaces.
std::vector<std::string> lines(std::string_view text);

// The level each command needs: the table's, changed by the map server's
// config (mapServer.gmCommandLevels). In the registry's context.
class Levels {
 public:
  Levels();
  // Changes the levels of the commands `overrides` names; returns the
  // names that are no command's.
  std::vector<std::string> set(const std::vector<Core::Config::GmCommandLevel>& overrides);
  // The level `command` needs (out of reach for none).
  uint16_t of(std::string_view command) const;
  // Whether `level` may use any command at all.
  bool uses_commands(uint16_t level) const;

 private:
  std::map<std::string, uint16_t, std::less<>> levels_;
};

// Runs a `/` line for `entity`; false (nothing done, nothing answered) when
// its level is below every command's.
bool execute(EntitySystem& entitySystem, Entity entity, const std::string& line);

// An ISC_GM the char server brought to `entity`, a character on this map: a
// GM's request from another map (answered to that GM), or the answer to a
// request of `entity`'s (`gm` names the one who answers; dropped unless
// `entity` asked it).
void isc(EntitySystem& entitySystem, Entity entity, const RoseCommon::Packet::IscGm& packet);

// The wait for an answer about `name` is over: tells `gm` that no map
// answered, unless one did.
void no_answer(EntitySystem& entitySystem, Entity gm, const std::string& name);

}  // namespace Gm
