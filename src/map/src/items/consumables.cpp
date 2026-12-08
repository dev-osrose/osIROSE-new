#include "items/consumables.h"
#include "riding/ride.h"
#include "skills/learning.h"
#include "skills/scrolls.h"

#include "combat/battle_stats.h"
#include "combat/experience.h"
#include "components/basic_info.h"
#include "components/inventory.h"
#include "components/item.h"
#include "components/life.h"
#include "components/magic.h"
#include "components/stamina.h"
#include "entity_system.h"
#include "game_data.h"
#include "items/slots.h"
#include "outbox.h"
#include "srv_set_item.h"
#include "srv_use_item.h"

#include <algorithm>
#include <array>

// PAKCS_USE_ITEM (classUSER::Use_InventoryITEM).
namespace Items {
namespace {
using namespace RoseCommon::Packet;

// States that give over time (status_db.json Type).
constexpr uint16_t hp_over_time = 1;
constexpr uint16_t mp_over_time = 2;

// Consumable kinds (subtypes) later rows do: event items (quests), and two
// that extend services.
constexpr std::array<uint16_t, 3> not_yet{315, 316, 321};
constexpr uint16_t scroll = 313;      // casts the skill its value names (USE_ITEM_SKILL_DOING)
constexpr uint16_t skill_book = 314;  // teaches the skill row its value names
constexpr uint16_t fuel = 317;  // USE_ITEM_FUEL: for the mounted engine

bool cooled_down(const Registry& registry, Entity entity, const RoseCommon::ItemDef& def, Clock::time_point now) {
  const auto* cooldowns = registry.try_get<Component::ItemCooldowns>(entity);
  if (!cooldowns || def.cooldown_kind == 0 || def.cooldown_kind >= Component::ItemCooldowns::kinds) return true;
  const auto& started = cooldowns->started[def.cooldown_kind];
  return !started || now - *started > std::chrono::seconds(def.cooldown_s);
}

// A potion: each HP or MP state its state applies starts giving, unless one
// going of that kind may not be replaced.
void start_potions(Registry& registry, Entity entity, const RoseCommon::ItemDef& def, const GameData::Status& state) {
  const auto& data = *registry.ctx<std::shared_ptr<const GameData>>();
  auto potions = registry.all_of<Component::Potions>(entity) ? registry.get<Component::Potions>(entity)
                                                             : Component::Potions{};
  for (const auto& [status, per_second] : state.apply) {
    const auto* applied = data.status(status);
    if (!applied || per_second == 0 || (applied->type != hp_over_time && applied->type != mp_over_time)) continue;
    auto& slot = applied->type == hp_over_time ? potions.hp : potions.mp;
    if (slot && !yields_to(*slot, status, applied->can_duplicate)) continue;
    if (auto made = potion(status, def.add_stat_value, per_second)) slot = made;
  }
  if (potions.hp || potions.mp) registry.emplace_or_replace<Component::Potions>(entity, potions);
}

// At once: HP, MP or stamina, no more than the most.
void add_at_once(Registry& registry, Entity entity, const RoseCommon::ItemDef& def) {
  switch (def.add_stat_type) {
    case Battle::At::HP: {
      auto& life = registry.get<Component::Life>(entity);
      life.hp = std::min(life.hp + def.add_stat_value, life.maxHp);
      break;
    }
    case Battle::At::MP: {
      auto& magic = registry.get<Component::Magic>(entity);
      magic.mp = std::min(magic.mp + def.add_stat_value, magic.maxMp);
      break;
    }
    case Battle::At::STAMINA: {
      auto& stamina = registry.get<Component::Stamina>(entity).stamina;
      stamina = static_cast<uint16_t>(std::clamp<int32_t>(stamina + def.add_stat_value, 0, Battle::max_stamina));
      break;
    }
    default:
      break;
  }
}
}  // namespace

bool use_item(EntitySystem& es, Entity entity, size_t slot, Clock::time_point now, std::optional<uint16_t> target) {
  auto& registry = es.registry();
  auto& inventory = registry.get<Component::Inventory>(entity);
  const auto item = item_in_slot(inventory, slot);
  if (item == entt::null || !is_bag_slot(slot)) return false;
  const auto def = registry.get<RoseCommon::ItemDef>(item);
  auto& held = registry.get<Component::Item>(item);
  if (def.type != RoseCommon::ItemType::ITEM_CONSUMABLE || held.count < 1) return false;
  if (std::find(not_yet.begin(), not_yet.end(), def.subtype) != not_yet.end()) return false;
  if (def.need_stat_type != 0 && Battle::ability(registry, entity, def.need_stat_type).value_or(0) < def.need_stat_value) {
    return false;
  }
  if (!cooled_down(registry, entity, def, now)) return false;

  const auto& data = *registry.ctx<std::shared_ptr<const GameData>>();
  std::optional<SkillCast::Warp> warp;
  if (def.subtype == fuel) {
    if (!Riding::refuel(registry, entity, def.add_stat_value)) return false;
  } else if (def.subtype == scroll) {
    const auto read = SkillCast::read_scroll(es, entity, static_cast<uint16_t>(def.add_stat_value), target, now);
    if (!read.used) return false;
    warp = read.warp;
  } else if (def.subtype == skill_book) {
    if (!Skillset::read_book(registry, entity, static_cast<uint16_t>(def.add_stat_value))) return false;
  } else if (const auto* state = def.status_id ? data.status(def.status_id) : nullptr) {
    start_potions(registry, entity, def, *state);
  } else {
    add_at_once(registry, entity, def);
  }
  if (def.cooldown_kind != 0 && def.cooldown_kind < Component::ItemCooldowns::kinds) {
    registry.get_or_emplace<Component::ItemCooldowns>(entity).started[def.cooldown_kind] = now;
  }

  // One fewer; everyone in view sees it used, the user its slot.
  auto& outbox = registry.ctx<Outbox>();
  const auto id = registry.get<Component::BasicInfo>(entity).id;
  outbox.send(Outbox::To::Nearby, entity, SrvUseItem::create(id, def.id));
  if (--held.count == 0) {
    inventory.items[slot] = entt::null;
    registry.destroy(item);
    SrvSetItem::IndexAndItem empty;
    empty.set_index(slot);
    auto set = SrvSetItem::create();
    set.add_items(empty);
    outbox.send(Outbox::To::Entity, entity, std::move(set));
  } else {
    auto used = SrvUseItem::create(id, def.id);
    used.add_slot(static_cast<uint8_t>(slot));
    outbox.send(Outbox::To::Entity, entity, std::move(used));
  }
  if (warp) es.teleport_entity(entity, warp->x, warp->y, warp->map);
  return true;
}

void use_item_packet(EntitySystem& es, Entity entity, const CliUseItem& packet) {
  const auto target = packet.get_target();
  use_item(es, entity, packet.get_index(), Clock::now(),
           target.empty() ? std::nullopt : std::optional<uint16_t>{target.front()});
}
}  // namespace Items
