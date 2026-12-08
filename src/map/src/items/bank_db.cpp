#include "items/bank_db.h"

#include "connection.h"

namespace Items {
namespace {
// Whether `holder` holds the account's bank now.
bool holds(sqlpp::mysql::connection& db, uint32_t account, uint32_t holder) {
  const Core::BankTable banks{};
  const auto rows = db(sqlpp::select(banks.holder).from(banks).where(banks.accountId == account).for_update());
  return !rows.empty() && rows.front().holder == holder;
}
}  // namespace

std::optional<BankRows> claim_bank(sqlpp::mysql::connection& db, uint32_t account, uint32_t holder) {
  const Core::BankTable banks{};
  const Core::StorageTable storage{};
  const Core::SessionTable sessions{};
  if (db(sqlpp::select(banks.accountId).from(banks).where(banks.accountId == account)).empty()) {
    db(sqlpp::insert_into(banks).set(banks.accountId = account));
  }
  // Free, already its, or its holder is on no map.
  db(sqlpp::update(banks)
         .set(banks.holder = holder)
         .where(banks.accountId == account and
                (banks.holder.is_null() or banks.holder == holder or
                 not sqlpp::exists(sqlpp::select(sessions.id).from(sessions).where(sessions.charid == banks.holder)))));
  const auto found =
      db(sqlpp::select(banks.money, banks.password, banks.holder).from(banks).where(banks.accountId == account));
  if (found.empty() || found.front().holder != holder) return std::nullopt;

  BankRows bank{found.front().money, found.front().password ? std::optional<std::string>{*found.front().password}
                                                            : std::nullopt,
                {}};
  for (const auto& row : db(sqlpp::select(sqlpp::all_of(storage)).from(storage).where(storage.accountId == account))) {
    Component::Item item{};
    item.count = static_cast<uint32_t>(row.amount);
    item.refine = static_cast<uint8_t>(row.refine);
    item.durability = static_cast<uint8_t>(row.durability);
    item.life = static_cast<uint16_t>(row.life);
    item.gemOpt = static_cast<uint16_t>(row.gemOpt);
    item.hasSocket = row.socket != 0;
    item.isAppraised = row.appraised != 0;
    bank.items.push_back(
        {static_cast<uint16_t>(row.slot), static_cast<uint8_t>(row.itemtype), static_cast<uint16_t>(row.itemid), item});
  }
  return bank;
}

bool write_bank(sqlpp::mysql::connection& db, uint32_t account, uint32_t holder, const BankRows& bank) {
  const Core::BankTable banks{};
  const Core::StorageTable storage{};
  db.start_transaction();
  try {
    if (!holds(db, account, holder)) {
      db.rollback_transaction();
      return false;
    }
    db(sqlpp::update(banks)
           .set(banks.money = bank.money, banks.password = bank.password)
           .where(banks.accountId == account));
    db(sqlpp::delete_from(storage).where(storage.accountId == account));
    for (const auto& [slot, type, id, item] : bank.items) {
      db(sqlpp::insert_into(storage).set(
          storage.accountId = account, storage.slot = slot, storage.itemtype = type, storage.itemid = id,
          storage.amount = item.count, storage.refine = item.refine, storage.durability = item.durability,
          storage.life = item.life, storage.gemOpt = item.gemOpt, storage.socket = item.hasSocket ? 1 : 0,
          storage.appraised = item.isAppraised ? 1 : 0));
    }
    db.commit_transaction();
    return true;
  } catch (...) {
    db.rollback_transaction();
    throw;
  }
}

BankStore database_banks() {
  return {[](uint32_t account, uint32_t holder) -> std::optional<BankRows> {
            auto db = Core::connectionPool.getConnection<Core::Osirose>();
            return claim_bank(db.get(), account, holder);
          },
          [](uint32_t account, uint32_t holder, const BankRows& bank) {
            auto db = Core::connectionPool.getConnection<Core::Osirose>();
            write_bank(db.get(), account, holder, bank);
          }};
}
}  // namespace Items
