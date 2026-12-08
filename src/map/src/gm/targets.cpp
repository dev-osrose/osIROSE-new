#include "entity_system.h"

#include "components/basic_info.h"
#include "components/client.h"
#include "call.h"
#include "gm/commands.h"

namespace Gm {

Target player(const Call& call, const std::string* name, std::string_view command) {
  const auto& registry = call.es.registry();
  auto entity = call.gm;
  if (name) {
    entity = call.es.get_entity_from_name(*name);
    if (entity == entt::null || !registry.all_of<Component::Client>(entity)) {
      return {entt::null, {}, "Character " + *name + " is not on this map"};
    }
  }
  if (entity != call.gm) {
    const auto other = std::string(command) + " other";
    if (find(other) && call.level < levels(call.es).of(other)) {
      return {entt::null, {}, "No permission for " + std::string(command) + " on another: only for yourself"};
    }
    if (const auto why = above(call, entity)) return {entt::null, {}, *why};
  }
  return {entity, registry.get<Component::BasicInfo>(entity).name, {}};
}

bool is_me(const Call& call, const std::string& name) {
  return call.es.registry().get<Component::BasicInfo>(call.gm).name == name;
}

std::optional<std::string> above(const Call& call, Entity target) {
  const auto& registry = call.es.registry();
  const auto* client = registry.try_get<Component::Client>(target);
  if (target == call.gm || !client || client->access_level <= call.level) return std::nullopt;
  return registry.get<Component::BasicInfo>(target).name + " is above your level";
}

}  // namespace Gm
