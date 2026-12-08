#include "items/economy.h"

namespace Items {
namespace {
using RoseCommon::ItemType;

// Consumables and materials whose price follows their own item rate
// (IsEssentialGoods).
bool essential(uint16_t subtype) { return (subtype >= 421 && subtype <= 428) || subtype == 311 || subtype == 312; }

bool equipment(uint8_t type) {
  return (type >= ItemType::ITEM_GOGGLES && type <= ItemType::ITEM_BACKPACK) || type == ItemType::ITEM_WEAPON_R ||
         type == ItemType::ITEM_WEAPON_L || type == ItemType::ITEM_RIDING;
}

bool goods(uint8_t type) { return type == ItemType::ITEM_RING || (type >= ItemType::ITEM_CONSUMABLE && type <= ItemType::ITEM_ETC2); }

// The rate a good's price follows: its own item rate, or the town's.
int32_t rate_of(const RoseCommon::ItemDef& def) {
  const bool own = (def.type == ItemType::ITEM_CONSUMABLE || def.type == ItemType::ITEM_ETC) && essential(def.subtype);
  return own ? item_rate : town_rate;
}
}  // namespace

RoseCommon::Packet::SrvGlobalVars global_vars(uint32_t flags) {
  auto vars = RoseCommon::Packet::SrvGlobalVars::create();
  std::array<uint8_t, RoseCommon::MAX_SELL_TYPE> rates;
  rates.fill(static_cast<uint8_t>(item_rate));
  vars.set_world_product(world_product)
      .set_update_time(static_cast<int32_t>(economy_time))
      .set_world_rate(world_rate)
      .set_town_rate(static_cast<uint8_t>(town_rate))
      .set_item_rate(rates)
      .set_flags(flags);
  return vars;
}

int64_t buy_price(const RoseCommon::ItemDef& def) {
  const auto base = static_cast<float>(def.buy_price);
  const auto rate = static_cast<float>(def.sell_price);
  if (equipment(def.type)) return static_cast<int64_t>(base * (def.quality + 50.f) / 100.f + 0.5f);
  if (goods(def.type)) return static_cast<int64_t>(base * (1.f + (rate_of(def) - 50.f) * rate / 1000.f) + 0.5f);
  return 0;
}

int64_t sell_price(const Component::Item& item, const RoseCommon::ItemDef& def, const GameData& data) {
  const auto base = static_cast<float>(def.buy_price);
  const auto rate = static_cast<int32_t>(def.sell_price);
  if (equipment(def.type)) {
    const auto* gem = item.isAppraised ? data.item(ItemType::ITEM_ETC_GEM, item.gemOpt) : nullptr;
    const float gem_part = gem ? static_cast<float>(gem->buy_price) * 0.2f : 0.f;
    return static_cast<int64_t>(base * static_cast<float>(40 + item.refine) * static_cast<float>(200 + item.durability) *
                                    static_cast<float>(200 - world_rate) / 1'000'000.f *
                                    (static_cast<float>(4000 + item.life) / 14000.f) +
                                gem_part);
  }
  if (goods(def.type)) {
    return static_cast<int64_t>(base * static_cast<float>(1000 + (rate_of(def) - 50) * rate) *
                                static_cast<float>(200 - world_rate) / 180'000.f);
  }
  return 0;
}
}  // namespace Items
