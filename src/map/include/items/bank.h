#pragma once

#include "components/item.h"
#include "entity.h"
#include "itemdb.h"
#include "items/consumables.h"

#include "cli_bank_list_req.h"
#include "cli_bank_move_item.h"
#include "cli_bank_move_money.h"

#include <chrono>
#include <functional>
#include <optional>
#include <string>
#include <vector>

class EntitySystem;
namespace Component {
struct Bank;
}

// The account's bank (Recv_cli_BANK_LIST_REQ, Recv_cli_MOVE_ITEM and
// Recv_cli_MOVE_ZULY): claimed for the character that first opens it, held
// by it from then on and saved with it. A bank with a password opens only
// with it.
namespace Items {
constexpr size_t bank_main_end = 120;  // 0-119: BANKSLOT_DEFAULT 90 and the paid BANKSLOT_ADDON 30, open to all
constexpr uint8_t most_wrong = 5;      // wrong passwords in a row before a wait
constexpr auto wrong_wait = std::chrono::minutes(1);
constexpr auto change_every = std::chrono::seconds(5);  // hashing a password takes a while

// One item of a bank as it is kept.
struct StoredItem {
  uint16_t slot = 0;
  uint8_t type = 0;
  uint16_t id = 0;
  Component::Item item{};
};

struct BankRows {
  int64_t money = 0;
  std::optional<std::string> password;  // its hash
  std::vector<StoredItem> items;
};

// Where banks are kept (in the registry's context): the database, or a
// test's.
struct BankStore {
  // `account`'s bank, now held by `holder`; none while another of the
  // account's characters holds it. Throws when it cannot be read.
  std::function<std::optional<BankRows>(uint32_t account, uint32_t holder)> claim;
  // Writes it, if `holder` still holds it.
  std::function<void(uint32_t account, uint32_t holder, const BankRows&)> save;
};

// What keeping `count` of an item costs (CCal::Get_StorageFEE).
int64_t storage_fee(const RoseCommon::ItemDef&, uint32_t count);
// Whether an item may go in the bank (IsEnableKEEPING): unrestricted ones,
// or those marked for it; the account's characters share the bank.
bool keepable(const RoseCommon::ItemDef&);

void bank_list(EntitySystem&, Entity, const RoseCommon::Packet::CliBankListReq&, Clock::time_point now);
void bank_list_packet(EntitySystem&, Entity, const RoseCommon::Packet::CliBankListReq&);
void bank_move_item(EntitySystem&, Entity, const RoseCommon::Packet::CliBankMoveItem&);
void bank_move_money(EntitySystem&, Entity, const RoseCommon::Packet::CliBankMoveMoney&);
// Writes the bank `entity` holds, if it holds one.
void save_bank(EntitySystem&, Entity);
}  // namespace Items
