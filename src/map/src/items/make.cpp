#include "items/make.h"

#include "combat/battle_stats.h"
#include "components/basic_info.h"
#include "components/inventory.h"
#include "components/item.h"
#include "components/level.h"
#include "components/life.h"
#include "components/magic.h"
#include "components/skills.h"
#include "craft_common.h"
#include "entity_system.h"
#include "items/bag.h"
#include "items/economy.h"
#include "items/make_formulas.h"
#include "outbox.h"

#include "srv_craft_reply.h"
#include "srv_craft_status.h"

using namespace RoseCommon;
using namespace RoseCommon::Packet;
using Result = SrvCraftReply::CraftResult;

namespace Items {
namespace {
constexpr uint16_t full_life = 1000;

// Pays what the skill row costs, if all of it can be paid (HP has to leave
// 1). Making skills cost MP alone; any other cost is not paid.
bool pay_skill(Registry& registry, Entity entity, const GameData::Skill& skill) {
  auto& hp = registry.get<Component::Life>(entity).hp;
  auto& mp = registry.get<Component::Magic>(entity).mp;
  int32_t hp_cost = 0, mp_cost = 0;
  for (const auto& [ability, value] : skill.costs) {
    if (ability == 0 || value <= 0) continue;
    if (ability == Battle::At::HP) {
      hp_cost += value;
    } else if (ability == Battle::At::MP) {
      mp_cost += value;
    } else {
      return false;
    }
  }
  if ((hp_cost > 0 && hp <= hp_cost) || mp < mp_cost) return false;
  hp -= hp_cost;
  mp -= mp_cost;
  return true;
}

void send_reply(Registry& registry, Entity entity, SrvCraftReply&& reply) {
  registry.ctx<Outbox>().send(Outbox::To::Entity, entity, std::move(reply));
}

void show_status(Registry& registry, Entity entity, SrvCraftStatus::CraftStatus status, int8_t type, int16_t id) {
  registry.ctx<Outbox>().send(Outbox::To::Nearby, entity,
                              SrvCraftStatus::create(registry.get<Component::BasicInfo>(entity).id, status, type, id));
}
}  // namespace

void make_item(EntitySystem& es, Entity entity, const CliCraftReq& packet, const Battle::Roll& roll) {
  auto& registry = es.registry();
  const auto& data = es.game_data();
  if (packet.get_type() <= 0 || packet.get_id() <= 0) return;
  // The item has a product row, and the skill in the slot its making number
  // at its skill level or above.
  const auto* def = data.item(static_cast<uint8_t>(packet.get_type()), static_cast<uint16_t>(packet.get_id()));
  if (!def || def->make_number == 0) return;
  const auto* product = data.product(def->crafting_id);
  const auto& learned = registry.get<Component::Skills>(entity).skills;
  if (!product || packet.get_slot() >= learned.size()) return;
  const auto row = data.skills.find(learned[packet.get_slot()].get_id());
  if (row == data.skills.end() || row->second.power != def->make_number || row->second.level < def->skill_level) {
    return;
  }
  const auto refuse = [&](Result result) { send_reply(registry, entity, SrvCraftReply::create(result, 0, {})); };
  if (!pay_skill(registry, entity, row->second)) return refuse(Result::INVALID_CONDITION);

  std::vector<size_t> slots;
  for (const auto slot : packet.get_material_slots()) slots.push_back(slot < 0 ? 0 : static_cast<size_t>(slot));
  const auto steps_in = product->materials.size();
  const auto all = craft::materials_for(registry, entity, *product, slots, steps_in, craft::bag_first,
                                        craft::bag_last + 1);
  if (all.why != craft::Materials::Ok) {
    return refuse(all.why == craft::Materials::Short ? Result::MISSING_ITEM : Result::INVALID_ITEM);
  }
  const making::Maker maker{Battle::ability(registry, entity, Battle::At::CON).value_or(0),
                            Battle::ability(registry, entity, Battle::At::SENSE).value_or(0),
                            registry.get<Component::Level>(entity).level, row->second.level, world_product};
  const making::Recipe recipe{def->crafting_difficulty, def->quality, static_cast<int32_t>(steps_in), all.quality};
  show_status(registry, entity, SrvCraftStatus::CRAFT_START, static_cast<int8_t>(def->type),
              static_cast<int16_t>(def->id));
  std::vector<uint32_t> rolls;
  for (size_t n = 0; n < steps_in; ++n) rolls.push_back(craft::below(roll, 100));
  const auto steps = making::steps(maker, recipe, rolls);

  if (steps.failed_at) {
    // The materials of the steps reached are used.
    const auto reached = craft::materials_for(registry, entity, *product, slots, *steps.failed_at + 1,
                                              craft::bag_first, craft::bag_last + 1);
    craft::use_materials(registry, entity, reached.counts);
    return send_reply(registry, entity,
                      SrvCraftReply::create(Result::FAIL, static_cast<int16_t>(*steps.failed_at), steps.reached));
  }
  // Room before anything is used: using the materials only makes more.
  if (!room_for(registry, entity, *def, 1)) return refuse(Result::INVALID_CONDITION);
  craft::use_materials(registry, entity, all.counts);
  const auto slot = *room_for(registry, entity, *def, 1);
  auto& items = registry.get<Component::Inventory>(entity).items;
  if (items[slot] != entt::null) {
    ++registry.get<Component::Item>(items[slot]).count;
  } else {
    items[slot] = es.create_item(static_cast<uint8_t>(def->type), def->id);
    if (!def->is_stackable) {
      const auto made = making::made(maker, recipe, def->durability, def->rarity_type, steps.plus,
                                     {craft::below(roll, 100), craft::below(roll, 100), craft::below(roll, 100)});
      auto& item = registry.get<Component::Item>(items[slot]);
      item.life = full_life;
      item.durability = made.durability;
      item.hasSocket = made.has_socket;
      item.isAppraised = made.is_appraised;
      item.gemOpt = made.option;
    }
  }
  auto reply = SrvCraftReply::create(Result::SUCCESS, static_cast<int16_t>(slot), steps.reached);
  // The item made, one of a stack.
  auto shown = es.item_to_item<SrvCraftReply>(items[slot]);
  if (def->is_stackable) {
    auto one = shown.get_data();
    one.set_count(1);
    shown.set_data(one);
  }
  reply.set_item(shown);
  send_reply(registry, entity, std::move(reply));
}

void make_item_packet(EntitySystem& es, Entity entity, const CliCraftReq& packet) {
  make_item(es, entity, packet, Battle::dice());
}

void craft_report(EntitySystem& es, Entity entity, const CliCraftStatus& packet) {
  const auto status = packet.get_stats();
  if (status != CliCraftStatus::UPGRADE_SUCCESS && status != CliCraftStatus::UPGRADE_FAIL) return;
  show_status(es.registry(), entity, static_cast<SrvCraftStatus::CraftStatus>(status), packet.get_type(),
              packet.get_id());
}
}  // namespace Items
