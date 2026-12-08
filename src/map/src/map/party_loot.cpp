#include "map/party_loot.h"

#include "components/basic_info.h"
#include "components/inventory.h"
#include "components/item.h"
#include "components/party.h"
#include "components/position.h"
#include "entity_system.h"
#include "items/bag.h"
#include "items/loot.h"
#include "outbox.h"
#include "srv_party_item.h"
#include "srv_set_money.h"

#include <limits>

using namespace RoseCommon::Packet;

namespace {
// Each member of the picker's party on its map, by its place in the party;
// null for those elsewhere.
std::vector<Entity> members_here(EntitySystem& es, Entity picker, const Component::Party& party) {
  auto& registry = es.registry();
  const auto map = registry.get<Component::Position>(picker).map;
  std::vector<Entity> here;
  for (const auto& m : party.members) {
    const auto member = es.get_entity_from_name(m.name);
    const auto* pos = member == entt::null ? nullptr : registry.try_get<Component::Position>(member);
    here.push_back(pos && pos->map == map && registry.all_of<Component::Inventory>(member) ? member : entt::null);
  }
  return here;
}

void share_money(EntitySystem& es, const std::vector<Entity>& here, Entity field) {
  auto& registry = es.registry();
  const auto count = static_cast<int64_t>(std::ranges::count_if(here, [](Entity e) { return e != entt::null; }));
  const auto each = static_cast<int64_t>(registry.get<Component::Item>(field).count) / count + 1;
  for (const auto member : here) {
    if (member == entt::null) continue;
    auto& zuly = registry.get<Component::Inventory>(member).zuly;
    zuly += std::min(each, std::numeric_limits<int64_t>::max() - zuly);
    registry.ctx<Outbox>().send(Outbox::To::Entity, member, SrvSetMoney::create(zuly));
  }
  Items::take_up(registry, field);
}
}  // namespace

bool Party::pickup(EntitySystem& es, Entity picker, Entity field, uint16_t item_id) {
  auto& registry = es.registry();
  const auto party = registry.get<Component::Party>(picker);  // a copy: giving may change components
  const auto here = members_here(es, picker, party);
  const bool money = registry.get<Component::Item>(field).is_zuly;
  if (!(party.rule & item_in_order)) {
    if (!money) return false;
    share_money(es, here, field);
    return true;
  }
  const size_t page = money ? std::numeric_limits<size_t>::max()
                            : Items::page_first(registry.get<RoseCommon::ItemDef>(field).type);
  auto& last = registry.ctx_or_set<Turns>().last[{party.id, page}];
  const auto shown = es.item_to_item<SrvPartyItem>(field);
  for (size_t tried = 0; tried < here.size(); ++tried) {
    const auto turn = (last + 1 + tried) % here.size();
    const auto member = here[turn];
    if (member == entt::null) continue;
    if (!Items::give(es, member, field, item_id)) return false;
    last = turn;
    const auto target = registry.get<Component::BasicInfo>(member).id;
    for (size_t i = 0; i < party.members.size(); ++i) {
      if (i != turn) registry.ctx<Outbox>().send_to_character(party.members[i].name, SrvPartyItem::create(target, shown));
    }
    return true;
  }
  return false;
}
