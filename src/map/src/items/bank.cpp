#include "items/bank.h"

#include "chat/whisper_chat.h"
#include "components/bank.h"
#include "components/basic_info.h"
#include "components/inventory.h"
#include "entity_system.h"
#include "items/bag.h"
#include "items/bank_password.h"
#include "logconsole.h"
#include "outbox.h"

#include "srv_bank_list_reply.h"
#include "srv_bank_move_item.h"
#include "srv_bank_move_money.h"

using namespace RoseCommon::Packet;
using Reply = SrvBankListReply::BankListReply;

namespace Items {
namespace {
constexpr uint16_t keeping_allowed = 0x04;  // a restricted item that may still be kept
// The bag's four pages: neither worn equipment nor ammunition goes in.
constexpr size_t bag_first = RoseCommon::EquippedPosition::MAX_EQUIP_ITEMS;
constexpr size_t bag_end = bag_first + 4 * RoseCommon::TAB_SIZE;

void error(const std::string& what) {
  if (auto logger = Core::CLog::GetLogger(Core::log_type::GENERAL).lock()) logger->error("{}", what);
}

void tell(Registry& registry, Entity entity, Reply reply) {
  registry.ctx<Outbox>().send(Outbox::To::Entity, entity, SrvBankListReply::create(reply));
}

Component::Bank loaded(EntitySystem& es, const BankRows& rows) {
  Component::Bank bank;
  bank.money = rows.money;
  bank.password = rows.password;
  for (const auto& kept : rows.items) {
    if (kept.slot < bank.items.size() && bank.items[kept.slot] == entt::null) {
      bank.items[kept.slot] = es.load_item(kept.type, kept.id, kept.item);
    }
  }
  return bank;
}

// The bank, open now: its items and money go to the client, the extra
// tab's in a list of their own.
void show(EntitySystem& es, Entity entity, Component::Bank& bank) {
  bank.open = true;
  const auto list = [&](size_t first, size_t end, Reply kind) {
    auto packet = SrvBankListReply::create(kind);
    for (size_t slot = first; slot < end; ++slot) {
      if (bank.items[slot] == entt::null) continue;
      SrvBankListReply::BankListItem item;
      item.set_index(static_cast<uint8_t>(slot));
      item.set_item(es.item_to_item<SrvBankListReply>(bank.items[slot]));
      packet.add_items(item);
    }
    return packet;
  };
  auto& outbox = es.registry().ctx<Outbox>();
  auto main = list(0, bank_main_end, Reply::INIT_DATA);
  main.set_money(bank.money);
  outbox.send(Outbox::To::Entity, entity, std::move(main));
  if (auto extra = list(bank_main_end, bank.items.size(), Reply::PLATINUM); !extra.get_items().empty()) {
    outbox.send(Outbox::To::Entity, entity, std::move(extra));
  }
}

// Opens a held bank when it has no password or the right one was given;
// else it stays locked and the client is told why.
void unlock(EntitySystem& es, Entity entity, Component::Bank& bank, const std::optional<std::string>& password,
            Clock::time_point now) {
  const bool waiting = now < bank.retry_at;
  if (!bank.password || (password && !waiting && password_matches(*password, *bank.password))) {
    bank.wrong = 0;
    return show(es, entity, bank);
  }
  if (password && !waiting && ++bank.wrong >= most_wrong) {
    bank.wrong = 0;
    bank.retry_at = now + wrong_wait;
  }
  tell(es.registry(), entity, password ? Reply::INVALID_PASSWORD : Reply::NEED_PASSWORD);
}

void open(EntitySystem& es, Entity entity, const std::optional<std::string>& password, Clock::time_point now) {
  auto& registry = es.registry();
  if (auto* bank = registry.try_get<Component::Bank>(entity)) {
    if (bank->open) return tell(registry, entity, Reply::SHOW_DATA);
    return unlock(es, entity, *bank, password, now);
  }
  const auto* account = registry.try_get<Component::Account>(entity);
  if (!account) return;
  std::optional<BankRows> rows;
  try {
    rows = registry.ctx<BankStore>().claim(account->id, registry.get<Component::BasicInfo>(entity).charId);
  } catch (const std::exception& e) {
    error(std::string{"could not load a bank: "} + e.what());
    return Chat::send_whisper(es, entity, "Your storage could not be opened; try again");
  }
  if (!rows) return Chat::send_whisper(es, entity, "Your storage is in use by another of your characters");
  unlock(es, entity, registry.emplace<Component::Bank>(entity, loaded(es, *rows)), password, now);
}

// Only an open bank's; empty to clear it. A new one is hashed at most every
// few seconds.
void change_password(Registry& registry, Entity entity, const std::string& password, Clock::time_point now) {
  auto* bank = registry.try_get<Component::Bank>(entity);
  if (!bank || !bank->open || (!password.empty() && !password_allowed(password))) return;
  if (password.empty()) {
    bank->password.reset();
    return tell(registry, entity, Reply::CLEARED_PASSWORD);
  }
  if (now < bank->changed_at + change_every) return;
  auto hash = hash_password(password);
  if (hash.empty()) return error("a bank password could not be hashed");
  bank->password = std::move(hash);
  bank->changed_at = now;
  tell(registry, entity, Reply::CHANGED_PASSWORD);
}

// Where `count` of `def` goes in the bank, among slots `first` to `end`: a
// stack of it with room anywhere before `end` (the lowest, as the original
// looks), else the first free slot.
std::optional<size_t> bank_room(const Registry& registry, const Component::Bank& bank, const RoseCommon::ItemDef& def,
                                uint32_t count, size_t first, size_t end) {
  for (size_t slot = 0; def.is_stackable && slot < end; ++slot) {
    const auto held = bank.items[slot];
    if (held == entt::null) continue;
    const auto& other = registry.get<RoseCommon::ItemDef>(held);
    if (other.type == def.type && other.id == def.id &&
        registry.get<Component::Item>(held).count + count <= RoseCommon::MAX_STACK) {
      return slot;
    }
  }
  for (size_t slot = first; slot < end; ++slot) {
    if (bank.items[slot] == entt::null) return slot;
  }
  return std::nullopt;
}

// Moves `count` of what `from` holds onto `to`: the same item's stack, or an
// empty slot.
void move_into(EntitySystem& es, Entity& from, Entity& to, uint32_t count) {
  auto& registry = es.registry();
  auto& item = registry.get<Component::Item>(from);
  if (to != entt::null) {
    registry.get<Component::Item>(to).count += count;
    if ((item.count -= count) == 0) {
      registry.destroy(from);
      from = entt::null;
    }
  } else if (count >= item.count) {
    to = std::exchange(from, entt::null);
  } else {
    item.count -= count;
    auto part = item;
    part.count = count;
    const auto& def = registry.get<RoseCommon::ItemDef>(from);
    to = es.load_item(def.type, def.id, part);
  }
}
}  // namespace

int64_t storage_fee(const RoseCommon::ItemDef& def, uint32_t count) {
  return (static_cast<int64_t>(def.buy_price) * 5 / 1000 + 1) * (static_cast<int64_t>(def.sell_price) + 1) * count;
}

bool keepable(const RoseCommon::ItemDef& def) { return def.usage == 0 || (def.usage & keeping_allowed); }

void bank_list(EntitySystem& es, Entity entity, const CliBankListReq& packet, Clock::time_point now) {
  const auto given = packet.get_password();
  const auto password = given.empty() ? std::nullopt : std::optional{given.front()};
  switch (packet.get_request()) {
    case CliBankListReq::OPEN:
      return open(es, entity, password, now);
    case CliBankListReq::CHANGE_PASSWORD:
      return change_password(es.registry(), entity, password.value_or(""), now);
  }
}

void bank_list_packet(EntitySystem& es, Entity entity, const CliBankListReq& packet) {
  bank_list(es, entity, packet, Clock::now());
}

void bank_move_item(EntitySystem& es, Entity entity, const CliBankMoveItem& packet) {
  auto& registry = es.registry();
  auto* bank = registry.try_get<Component::Bank>(entity);
  if (!bank || !bank->open) return;
  auto& inventory = registry.get<Component::Inventory>(entity);
  const bool deposit = packet.get_mode() == CliBankMoveItem::INVENTORY_TO_BANK;
  if (!deposit && packet.get_mode() != CliBankMoveItem::BANK_TO_INVENTORY) return;
  const size_t from = packet.get_index();
  if (deposit ? (from < bag_first || from >= bag_end) : from >= bank->items.size()) return;
  auto& held = deposit ? inventory.items[from] : bank->items[from];
  if (held == entt::null) return;
  // What the client says the slot holds, as the original checks.
  const auto wire = packet.get_item();
  const auto def = registry.get<RoseCommon::ItemDef>(held);
  const auto& item = registry.get<Component::Item>(held);
  const uint32_t count = def.is_stackable ? wire.get_data().get_count() : 1;
  if (def.type != wire.get_header().get_type() || def.id != wire.get_header().get_id() || count == 0 ||
      count > RoseCommon::MAX_STACK || count > item.count) {
    return;
  }

  std::optional<size_t> to;
  if (deposit) {
    const auto fee = storage_fee(def, count);
    if (!keepable(def) || inventory.zuly < fee) return;
    const bool extra = packet.get_use_special_tab() == 1;
    to = bank_room(registry, *bank, def, count, extra ? bank_main_end : 0, extra ? bank->items.size() : bank_main_end);
    if (to) {
      move_into(es, held, bank->items[*to], count);
      inventory.zuly -= fee;
    }
  } else {
    to = room_for(registry, entity, def, count);
    if (to) move_into(es, held, inventory.items[*to], count);
  }
  // A slot of -1 is left alone by the client.
  const auto index = [](std::optional<size_t> slot) { return slot ? static_cast<int16_t>(*slot) : int16_t{-1}; };
  const auto in_bag = deposit ? std::optional{from} : to;
  const auto in_bank = deposit ? to : std::optional{from};
  const auto shown = [&](std::optional<size_t> slot, const auto& items) {
    return es.item_to_item<SrvBankMoveItem>(slot ? items[*slot] : entt::null);
  };
  registry.ctx<Outbox>().send(Outbox::To::Entity, entity,
                              SrvBankMoveItem::create(index(in_bag), index(in_bank), shown(in_bag, inventory.items),
                                                      shown(in_bank, bank->items), inventory.zuly));
}

void bank_move_money(EntitySystem& es, Entity entity, const CliBankMoveMoney& packet) {
  auto& registry = es.registry();
  auto* bank = registry.try_get<Component::Bank>(entity);
  if (!bank || !bank->open) return;
  auto& zuly = registry.get<Component::Inventory>(entity).zuly;
  const bool deposit = packet.get_mode() == CliBankMoveMoney::INVENTORY_TO_BANK;
  if (!deposit && packet.get_mode() != CliBankMoveMoney::BANK_TO_INVENTORY) return;
  auto& from = deposit ? zuly : bank->money;
  auto& to = deposit ? bank->money : zuly;
  const auto amount = packet.get_amount();
  if (amount <= 0 || amount > from) return;
  from -= amount;
  to += amount;
  registry.ctx<Outbox>().send(Outbox::To::Entity, entity, SrvBankMoveMoney::create(zuly, bank->money));
}

void save_bank(EntitySystem& es, Entity entity) {
  auto& registry = es.registry();
  const auto* bank = registry.try_get<Component::Bank>(entity);
  const auto* account = registry.try_get<Component::Account>(entity);
  if (!bank || !account) return;
  BankRows rows{bank->money, bank->password, {}};
  for (size_t slot = 0; slot < bank->items.size(); ++slot) {
    if (const auto held = bank->items[slot]; held != entt::null) {
      const auto& def = registry.get<RoseCommon::ItemDef>(held);
      rows.items.push_back({static_cast<uint16_t>(slot), static_cast<uint8_t>(def.type), def.id,
                            registry.get<Component::Item>(held)});
    }
  }
  try {
    registry.ctx<BankStore>().save(account->id, registry.get<Component::BasicInfo>(entity).charId, rows);
  } catch (const std::exception& e) {
    error(std::string{"could not save a bank: "} + e.what());
  }
}
}  // namespace Items
