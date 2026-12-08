#include "entity_system.h"

#include "call.h"
#include "components/basic_info.h"
#include "game_data.h"
#include "skills/learning.h"

#include <spdlog/fmt/fmt.h>

// /skill: a skill learned without its needs or points, one forgotten, or
// skills reset (reward 30), the GM's own or a player's. The client is told
// each slot as a quest reward's skill tells it.
namespace Gm {
namespace {
std::string grant(Call& call, const Target& target, uint16_t id) {
  auto& registry = call.es.registry();
  if (!registry.ctx<std::shared_ptr<const GameData>>()->skill(id)) return fmt::format("No skill {}", id);
  const auto slot = Skillset::grant(registry, target.entity, id);
  if (!slot) return fmt::format("{} has no room for skill {}", target.name, id);
  Skillset::tell(registry, target.entity, Skillset::LearnResult::SUCCEEDED, *slot, id);
  Skillset::changed(registry, target.entity);
  return fmt::format("{}: skill {} in slot {}", target.name, id, *slot);
}

std::string forget(Call& call, const Target& target, uint16_t id) {
  auto& registry = call.es.registry();
  const auto forgotten = Skillset::forget(registry, target.entity, id);
  if (!forgotten) return fmt::format("{} does not know skill {}", target.name, id);
  Skillset::forgot(registry, target.entity, *forgotten);
  Skillset::changed(registry, target.entity);
  // By the row it had (another than `id` after a level-up).
  return fmt::format("{}: skill {} forgotten", target.name, forgotten->id);
}

std::string reset(Call& call, const Target& target) {
  auto& registry = call.es.registry();
  const auto forgotten = Skillset::reset(registry, target.entity);
  for (const auto& skill : forgotten) Skillset::forgot(registry, target.entity, skill);
  Skillset::changed(registry, target.entity);
  return fmt::format("{}: {} skills forgotten, {} skill points", target.name, forgotten.size(),
                     registry.get<Component::BasicInfo>(target.entity).skillPoints);
}
}  // namespace

std::string skill(Call& call) {
  const auto& args = call.args;
  const bool reset_all = !args.empty() && args[0] == "reset";
  const bool forgetting = !args.empty() && args[0] == "forget";
  // The words before the optional name.
  const size_t words = reset_all ? 1 : forgetting ? 2 : 1;
  if (const auto why = arguments(call, words, words + 1)) return *why;
  const auto id = reset_all ? std::optional<uint16_t>{0} : number<uint16_t>(args[words - 1]);
  if (!id) return invalid(call, args[words - 1], "skill id", "a whole number, 0-65535");
  const auto target = player(call, args.size() > words ? &args[words] : nullptr, "/skill");
  if (!target) return target.error;
  if (reset_all) return reset(call, target);
  return forgetting ? forget(call, target, *id) : grant(call, target, *id);
}
}  // namespace Gm
