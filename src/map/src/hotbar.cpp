#include "hotbar.h"

#include "connection.h"
#include "entity_system.h"
#include "outbox.h"

#include "srv_hotbar_set_icon_reply.h"

#include <algorithm>
#include <ranges>

using namespace RoseCommon::Packet;
using Request = CliHotbarSetIconReq;

namespace Hotbars {
void set_icon(EntitySystem& es, Entity entity, const Request& packet) {
  auto& registry = es.registry();
  const auto icon = packet.get_icon();
  const auto kind = icon.get_icon_type();
  // Empty, or one of the client's kinds (item to clan skill).
  const bool known = kind == 0 || (kind >= Request::ITEM && kind <= Request::CLANSKILL);
  auto& items = registry.get<Component::Hotbar>(entity).items;
  if (packet.get_index() >= items.size() || !known) return;
  auto& slot = items[packet.get_index()];
  slot.set_type(static_cast<uint8_t>(kind));
  slot.set_slotId(kind == 0 ? 0 : icon.get_icon_id());
  SrvHotbarSetIconReply::HotbarIcon shown;
  shown.set_icon_type(static_cast<SrvHotbarSetIconReply::HotbarIconType>(kind));
  shown.set_icon_id(slot.get_slotId());
  registry.ctx<Outbox>().send(Outbox::To::Entity, entity, SrvHotbarSetIconReply::create(packet.get_index(), shown));
}

void skill_slots_freed(Registry& registry, Entity entity, const std::vector<uint16_t>& slots) {
  for (auto&& [index, icon] : std::views::enumerate(registry.get<Component::Hotbar>(entity).items)) {
    if (icon.get_type() != Request::SKILL || std::ranges::find(slots, icon.get_slotId()) == slots.end()) continue;
    icon = {};
    registry.ctx<Outbox>().send(Outbox::To::Entity, entity,
                                SrvHotbarSetIconReply::create(static_cast<uint8_t>(index), {}));
  }
}

Icons load(sqlpp::mysql::connection& db, uint32_t character) {
  Core::HotbarTable hotbar{};
  Icons icons{};
  for (const auto& row :
       db(sqlpp::select(hotbar.slot, hotbar.type, hotbar.slotId).from(hotbar).where(hotbar.charId == character))) {
    if (row.slot >= icons.size()) continue;
    icons[row.slot].set_type(static_cast<uint8_t>(row.type));
    icons[row.slot].set_slotId(static_cast<uint16_t>(row.slotId));
  }
  return icons;
}

void save(sqlpp::mysql::connection& db, uint32_t character, const Icons& icons) {
  Core::HotbarTable hotbar{};
  db.start_transaction();
  try {
    db(sqlpp::delete_from(hotbar).where(hotbar.charId == character));
    for (size_t slot = 0; slot < icons.size(); ++slot) {
      if (icons[slot].get_type() == 0) continue;
      db(sqlpp::insert_into(hotbar).set(hotbar.charId = character, hotbar.slot = slot,
                                        hotbar.type = icons[slot].get_type(), hotbar.slotId = icons[slot].get_slotId()));
    }
    db.commit_transaction();
  } catch (...) {
    db.rollback_transaction();
    throw;
  }
}
}  // namespace Hotbars
