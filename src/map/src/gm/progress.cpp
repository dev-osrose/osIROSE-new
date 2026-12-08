#include "entity_system.h"

#include "call.h"
#include "combat/experience.h"
#include "components/basic_info.h"
#include "components/level.h"
#include "components/life.h"

#include <spdlog/fmt/fmt.h>

// /exp and /level: experience earned as a kill earns it (Battle::earn), so
// each level brings its points. Levels only go up.
namespace Gm {
namespace {
std::optional<std::string> dead(const Call& call, Entity target) {
  const auto& registry = call.es.registry();
  if (registry.get<Component::Life>(target).hp > 0) return std::nullopt;
  return registry.get<Component::BasicInfo>(target).name + " is dead: the dead earn nothing";
}

std::string progress_of(const Call& call, Entity target) {
  const auto& registry = call.es.registry();
  const auto& info = registry.get<Component::BasicInfo>(target);
  const auto& level = registry.get<Component::Level>(target);
  return fmt::format("level {}, {} experience, {} stat points, {} skill points", level.level, level.xp,
                     info.statPoints, info.skillPoints);
}

Battle::Progress progress(const Call& call, Entity target) {
  const auto& level = call.es.registry().get<Component::Level>(target);
  Battle::Progress p;
  p.level = level.level;
  p.xp = level.xp;
  p.penalty_xp = level.penaltyXp;
  return p;
}
}  // namespace

std::string exp(Call& call) {
  if (const auto why = arguments(call, 1, 2)) return *why;
  const auto amount = number<uint32_t>(call.args[0]);
  if (!amount || *amount == 0) return invalid(call, call.args[0], "amount", "a whole number, 1-4294967295");
  const auto target = player(call, call.args.size() > 1 ? &call.args[1] : nullptr, "/exp");
  if (!target) return target.error;
  if (const auto why = dead(call, target.entity)) return *why;
  Battle::earn(call.es, target.entity, *amount, 0);
  return fmt::format("{}: {} experience given; {}", target.name, *amount, progress_of(call, target.entity));
}

std::string level(Call& call) {
  if (const auto why = arguments(call, 1, 2)) return *why;
  const auto to = number<uint16_t>(call.args[0]);
  if (!to || *to < 1 || *to > Battle::max_level) {
    return invalid(call, call.args[0], "level", fmt::format("1-{}", Battle::max_level));
  }
  const auto target = player(call, call.args.size() > 1 ? &call.args[1] : nullptr, "/level");
  if (!target) return target.error;
  if (const auto why = dead(call, target.entity)) return *why;
  const auto now = progress(call, target.entity);
  if (*to < now.level) {
    return fmt::format("Levels only go up: {} is level {} (nothing takes one away)", target.name, now.level);
  }
  if (*to == now.level) return fmt::format("{} is level {} already", target.name, now.level);
  Battle::earn(call.es, target.entity, Battle::exp_to_level(now, *to), 0);
  return target.name + ": " + progress_of(call, target.entity);
}

}  // namespace Gm
