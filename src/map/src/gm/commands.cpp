#include "gm/commands.h"

#include "chat/whisper_chat.h"
#include "components/basic_info.h"
#include "components/client.h"
#include "entity_system.h"
#include "call.h"
#include "logconsole.h"

#include <spdlog/fmt/fmt.h>

#include <array>
#include <limits>
#include <sstream>

namespace Gm {
namespace {
// Other names of commands: {alias, command}.
constexpr std::array<std::pair<std::string_view, std::string_view>, 2> aliases{{{"/teleport", "/tp"},
                                                                                {"/halp", "/help"}}};

std::string_view alias(std::string_view name) {
  for (const auto& [other, command] : aliases) {
    if (name == other) return command;
  }
  return name;
}

bool usable(EntitySystem& es, uint16_t level, const Command& command) {
  return command.run && level >= levels(es).of(command.name);
}

// /help <command>: what it does, its arguments, level and examples.
std::string explain(EntitySystem& es, const Command& command) {
  auto text = fmt::format("Help for {}: {}\nUsage: {}\n{}", command.name, command.summary, command.usage,
                          command.arguments);
  const auto& in_force = levels(es);
  const auto* other = find(std::string(command.name) + " other");
  text += other ? fmt::format("\nLevel: {} on yourself, {} on another player", in_force.of(command.name),
                              in_force.of(other->name))
                : fmt::format("\nLevel: {}", in_force.of(command.name));
  for (const auto& example : lines(command.examples)) text += "\nExample: " + example;
  for (const auto& [other_name, name] : aliases) {
    if (name == command.name) text += fmt::format("\nAlias: {}", other_name);
  }
  return text;
}
}  // namespace

const Command* find(std::string_view name) {
  for (const auto& command : commands()) {
    if (command.name == name) return &command;
  }
  return nullptr;
}

Levels::Levels() {
  for (const auto& command : commands()) levels_.emplace(command.name, command.level);
}

std::vector<std::string> Levels::set(const std::vector<Core::Config::GmCommandLevel>& overrides) {
  std::vector<std::string> unknown;
  for (const auto& o : overrides) {
    if (const auto it = levels_.find(o.command); it != levels_.end()) {
      it->second = o.level;
    } else {
      unknown.push_back(o.command);
    }
  }
  return unknown;
}

uint16_t Levels::of(std::string_view command) const {
  const auto it = levels_.find(command);
  return it == levels_.end() ? std::numeric_limits<uint16_t>::max() : it->second;
}

bool Levels::uses_commands(uint16_t level) const {
  for (const auto& command : commands()) {
    if (command.run && level >= of(command.name)) return true;
  }
  return false;
}

const Levels& levels(EntitySystem& entitySystem) {
  static const Levels built_in;
  const auto* configured = entitySystem.registry().try_ctx<Levels>();
  return configured ? *configured : built_in;
}

std::string wrong(const Call& call, const std::string& problem) {
  return problem + "\nUsage: " + std::string(find(call.command)->usage);
}

std::optional<std::string> arguments(const Call& call, size_t min, size_t max) {
  const auto got = call.args.size();
  if (got < min) return wrong(call, fmt::format("Missing arguments: got {}, needs at least {}", got, min));
  if (got <= max) return std::nullopt;
  if (max == 0) return wrong(call, fmt::format("Too many arguments: got {}, takes none", got));
  return wrong(call, fmt::format("Too many arguments: got {}, takes at most {}", got, max));
}

std::string invalid(const Call& call, const std::string& text, std::string_view what, std::string_view valid) {
  return wrong(call, fmt::format("'{}' is not a valid {}: {}", text, what, valid));
}

std::string help(Call& call) {
  if (const auto why = arguments(call, 0, 1)) return *why;
  if (call.args.empty()) {
    std::string text = "Your commands by group; /help <command> explains one";
    std::string_view group;
    for (const auto& command : commands()) {
      if (!usable(call.es, call.level, command)) continue;
      if (command.group != group) text += fmt::format("\n{}:", group = command.group);
      text += fmt::format("\n- {}: {}", command.name, command.summary);
    }
    return text;
  }
  auto name = call.args[0];
  if (name.front() != '/') name = "/" + name;
  const auto* command = find(alias(name));
  if (!command || !usable(call.es, call.level, *command)) return "No command " + name + " for you; /help lists yours";
  return explain(call.es, *command);
}

std::vector<std::string> lines(std::string_view text) {
  std::vector<std::string> out;
  std::istringstream in{std::string(text)};
  for (std::string line; std::getline(in, line);) {
    std::string_view rest = line;
    while (rest.size() > max_line) {
      auto cut = rest.rfind(' ', max_line);
      if (cut == std::string_view::npos || cut == 0) cut = max_line;
      out.emplace_back(rest.substr(0, cut));
      rest.remove_prefix(cut);
      if (rest.front() == ' ') rest.remove_prefix(1);
    }
    // An empty whisper reads as one that failed.
    if (!rest.empty()) out.emplace_back(rest);
  }
  return out;
}

bool execute(EntitySystem& entitySystem, Entity entity, const std::string& line) {
  const auto* client = entitySystem.registry().try_get<Component::Client>(entity);
  const uint16_t level = client ? client->access_level : 0;
  if (!levels(entitySystem).uses_commands(level)) return false;
  std::istringstream words(line);
  std::string name;
  words >> name;
  const auto* command = find(alias(name));
  Call call{entitySystem, entity, level, command ? command->name : std::string_view{}, {}, {}};
  for (std::string word; words >> word;) call.args.push_back(word);
  if (const auto space = line.find(' '); space != std::string::npos) call.rest = line.substr(space + 1);
  std::string answer;
  if (!command || !usable(entitySystem, level, *command)) {
    answer = "Unknown command " + name + ", or no permission for it; /help lists yours";
  } else {
    if (auto log = Core::CLog::GetLogger(Core::log_type::GENERAL).lock()) {
      log->info("GM {} ({}): {}", entitySystem.registry().get<Component::BasicInfo>(entity).name, level, line);
    }
    answer = command->run(call);
  }
  for (const auto& whisper : lines(answer)) Chat::send_whisper(entitySystem, entity, whisper);
  return true;
}

}  // namespace Gm
