#include "skills/summon_life.h"

#include "components/basic_info.h"
#include "components/caller.h"
#include "components/client.h"
#include "components/gift.h"
#include "components/life.h"
#include "components/states.h"
#include "components/summons.h"
#include "dataconsts.h"
#include "entity_system.h"
#include "game_data.h"
#include "items/inventory.h"
#include "logconsole.h"
#include "skills/effects.h"
#include "skills/summon.h"

#include <algorithm>
#include <vector>

namespace Summon {
namespace {
constexpr int32_t item_code_unit = 1000;  // an item code: type × 1000 + id

uint16_t id_of(const Registry& registry, Entity entity) { return registry.get<Component::BasicInfo>(entity).id; }
}  // namespace

bool is_summon(const Registry& registry, Entity entity) {
  return registry.valid(entity) && registry.all_of<Component::Summoned, Component::Caller>(entity);
}

void life_time(Registry& registry) {
  const auto& statuses = registry.ctx<std::shared_ptr<const GameData>>()->statuses;
  const auto row = statuses.find(life_time_status);
  const int32_t take = row != statuses.end() && !row->second.apply.empty() ? row->second.apply.front().second : 0;
  std::vector<Entity> ending;
  registry.view<const Component::States, Component::Life>().each(
      [&](Entity e, const Component::States& states, Component::Life& life) {
        if (life.hp <= 0 || !states.by_kind.contains(Effects::Kind::LAST_LASTING)) return;
        if (life.hp > take) {
          life.hp -= take;
        } else {
          ending.push_back(e);
        }
      });
  for (const auto e : ending) die_by_own_hand(registry, e);
}

void die_by_own_hand(Registry& registry, Entity me) {
  const auto& life = registry.get<Component::Life>(me);
  if (life.hp <= 0) return;
  // Its own blow, logged as damage next: say whose it is.
  if (auto logger = Core::CLog::GetLogger(Core::log_type::GENERAL).lock()) {
    logger->debug("Entity {} ends itself ({} hp): its AI's CommitSuicide or its life time", id_of(registry, me),
                  life.hp);
  }
  registry.get_or_emplace<Component::Combat>(me).addDamage(id_of(registry, me), RoseCommon::DAMAGE_ACTION_IMMEDIATE,
                                                           life.hp);
}

void gone(Registry& registry, Entity summon) {
  if (!is_summon(registry, summon)) return;
  const auto owner = registry.get<Component::Caller>(summon).owner;
  auto* summons = registry.valid(owner) ? registry.try_get<Component::Summons>(owner) : nullptr;
  if (!summons) return;
  const auto need = registry.get<Component::Summoned>(summon).need;
  summons->count = static_cast<uint16_t>(summons->count - std::min(summons->count, need));
}

Component::tDamage credited(const Registry& registry, Entity attacker, Component::tDamage hit) {
  if (!is_summon(registry, attacker)) return hit;
  const auto owner = registry.get<Component::Caller>(attacker).owner;
  if (!registry.valid(owner)) return hit;
  hit.attacker_ = id_of(registry, owner);
  hit.value_ /= 2;
  return hit;
}

void give_owner(Registry& registry, Entity me, int32_t code, int32_t count) {
  if (!is_summon(registry, me) || code <= 0 || count <= 0) return;
  const auto owner = registry.get<Component::Caller>(me).owner;
  if (!registry.valid(owner) || !registry.all_of<Component::Client>(owner)) return;
  registry.emplace<Component::Gift>(registry.create(), owner, static_cast<uint8_t>(code / item_code_unit),
                                    static_cast<uint16_t>(code % item_code_unit), static_cast<uint32_t>(count));
}

void hand_gifts(EntitySystem& es) {
  auto& registry = es.registry();
  std::vector<Entity> handed;
  for (const auto [gift_entity, gift] : registry.view<const Component::Gift>().each()) {
    handed.push_back(gift_entity);
    if (!registry.valid(gift.to)) continue;
    const auto item = es.create_item(gift.type, gift.id, gift.count);
    if (item != entt::null && Items::add_item(es, gift.to, item) != Items::ReturnValue::OK) es.delete_entity(item);
  }
  for (const auto e : handed) registry.destroy(e);
}
}  // namespace Summon
