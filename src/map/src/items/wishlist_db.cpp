#include "items/wishlist_db.h"

#include "connection.h"
#include "itemdb.h"

namespace Items {

std::vector<Wish> wishes(const Registry& registry, const Component::Wishlist& wishlist) {
  std::vector<Wish> found;
  for (size_t slot = 0; slot < wishlist.items.size(); ++slot) {
    const auto e = wishlist.items[slot];
    if (e == entt::null) continue;
    const auto& def = registry.get<RoseCommon::ItemDef>(e);
    found.push_back({slot, static_cast<uint8_t>(def.type), def.id, registry.get<Component::Item>(e)});
  }
  return found;
}

void save_wishlist(sqlpp::mysql::connection& db, uint32_t character, const std::vector<Wish>& wishes) {
  const Core::InventoryTable rows{};
  db(sqlpp::delete_from(rows).where(rows.charId == character and rows.storageType == "wishlist"));
  for (const auto& w : wishes) {
    db(sqlpp::insert_into(rows).set(
        rows.charId = character, rows.slot = w.slot, rows.itemtype = w.type, rows.itemid = w.id,
        rows.amount = w.item.count, rows.refine = w.item.refine, rows.gemOpt = w.item.gemOpt,
        rows.socket = static_cast<int>(w.item.hasSocket), rows.durability = w.item.durability,
        rows.life = w.item.life, rows.appraised = w.item.isAppraised ? 1 : 0, rows.storageType = "wishlist"));
  }
}

}  // namespace Items
