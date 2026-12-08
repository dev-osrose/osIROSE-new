#include "gtest/gtest.h"

#include "chat/whisper_chat.h"
#include "components/bank.h"
#include "items/bank.h"
#include "items/bank_password.h"
#include "kit/item_kit.h"
#include "srv_bank_list_reply.h"
#include "srv_bank_move_item.h"
#include "srv_bank_move_money.h"
#include "srv_whisper_chat.h"

// The account's bank: PAKCS_BANK_LIST_REQ (open, password), _MOVE_ITEM and
// _MOVE_MONEY, against a bank kept in memory instead of the database.

using namespace ItemKit;
using namespace RoseCommon::Packet;
using RoseCommon::ItemType;
using Reply = SrvBankListReply::BankListReply;
using Clock = Items::Clock;

namespace {
constexpr uint32_t account = 77;
constexpr size_t bag = 12, consumables = 42;

RoseCommon::ItemDef priced(ItemType type, uint16_t id, uint32_t base, uint32_t rate, bool stacks, uint8_t usage = 0) {
  auto item = def(type, 0, id);
  item.buy_price = base;
  item.sell_price = rate;
  item.is_stackable = stacks;
  item.usage = usage;
  return item;
}
const auto sword = priced(ItemType::ITEM_WEAPON_R, 1, 1200, 0, false);       // fee (6 + 1) * 1
const auto potion = priced(ItemType::ITEM_CONSUMABLE, 2, 240, 1, true);      // fee (1 + 1) * 2 each
const auto bound = priced(ItemType::ITEM_WEAPON_R, 3, 100, 0, false, 2);     // not to be kept
const auto marked = priced(ItemType::ITEM_WEAPON_R, 4, 100, 0, false, 2 | 4);  // restricted, but for keeping

std::shared_ptr<GameData> data() {
  auto data = std::make_shared<GameData>();
  for (const auto& item : {sword, potion, bound, marked}) data->items[{static_cast<uint8_t>(item.type), item.id}] = item;
  return data;
}

struct Banked {
  std::unique_ptr<EntitySystem> es = TestKit::entity_system(data());
  Registry& registry = es->registry();
  Entity me = TestKit::character(*es, 501);
  std::optional<Items::BankRows> kept = Items::BankRows{};  // nullopt: another character holds it
  bool failing = false;
  int claims = 0;
  std::vector<uint32_t> saved_by;
  Clock::time_point now = Clock::now();

  Banked() {
    registry.emplace<Component::Account>(me, account);
    registry.get<Component::Inventory>(me).zuly = 1000;
    registry.ctx<Items::BankStore>() = Items::BankStore{
        [this](uint32_t who, uint32_t holder) -> std::optional<Items::BankRows> {
          EXPECT_EQ(account, who);
          EXPECT_EQ(501u, holder);
          ++claims;
          if (failing) throw std::runtime_error("no database");
          return kept;
        },
        [this](uint32_t, uint32_t holder, const Items::BankRows& rows) {
          saved_by.push_back(holder);
          kept = rows;
        }};
  }

  void list(CliBankListReq::BankListRequest request, std::optional<std::string> password = std::nullopt) {
    auto packet = CliBankListReq::create(request);
    if (password) packet.add_password(*password);
    Items::bank_list(*es, me, packet, now);
  }
  void open(std::optional<std::string> password = std::nullopt) { list(CliBankListReq::OPEN, password); }

  void move(CliBankMoveItem::BankMoveItemMode mode, uint8_t index, const RoseCommon::ItemDef& item, uint32_t count = 1,
            uint8_t extra = 0) {
    CliBankMoveItem::Item wire;
    CliBankMoveItem::Header header;
    header.set_type(item.type);
    header.set_id(item.id);
    CliBankMoveItem::Data body;
    body.set_count(count);
    wire.set_header(header);
    wire.set_data(body);
    Items::bank_move_item(*es, me, CliBankMoveItem::create(mode, index, wire, extra));
  }
  void deposit(uint8_t slot, const RoseCommon::ItemDef& item, uint32_t count = 1, uint8_t extra = 0) {
    move(CliBankMoveItem::INVENTORY_TO_BANK, slot, item, count, extra);
  }
  void withdraw(uint8_t slot, const RoseCommon::ItemDef& item, uint32_t count = 1) {
    move(CliBankMoveItem::BANK_TO_INVENTORY, slot, item, count);
  }

  Component::Bank& bank() { return registry.get<Component::Bank>(me); }
  int64_t zuly() { return registry.get<Component::Inventory>(me).zuly; }
  uint32_t count_at(Entity item) { return item == entt::null ? 0 : registry.get<Component::Item>(item).count; }

  template <typename Packet>
  std::vector<const Packet*> got() {
    std::vector<const Packet*> found;
    for (const auto& m : registry.ctx<Outbox>().messages) {
      if (const auto* p = dynamic_cast<const Packet*>(m.packet.get())) {
        EXPECT_EQ(Outbox::To::Entity, m.to);
        found.push_back(p);
      }
    }
    return found;
  }
  std::vector<Reply> replies() {
    std::vector<Reply> found;
    for (const auto* p : got<SrvBankListReply>()) found.push_back(p->get_reply());
    return found;
  }
  void clear() { registry.ctx<Outbox>().messages.clear(); }
};

Items::StoredItem stored(uint16_t slot, const RoseCommon::ItemDef& item, uint32_t count = 1) {
  Component::Item made{};
  made.count = count;
  made.life = 1000;
  made.durability = 40;
  made.isAppraised = true;
  return {slot, static_cast<uint8_t>(item.type), item.id, made};
}
}  // namespace

TEST(Bank, OpensWithItsItemsAndMoney) {
  Banked b;
  b.kept->money = 5000;
  b.kept->items = {stored(3, sword), stored(0, potion, 7), stored(125, potion, 2)};
  b.open();
  const auto shown = b.got<SrvBankListReply>();
  ASSERT_EQ(2u, shown.size());
  EXPECT_EQ(Reply::INIT_DATA, shown[0]->get_reply());
  EXPECT_EQ(5000, shown[0]->get_money());
  const auto main = shown[0]->get_items();
  ASSERT_EQ(2u, main.size());
  EXPECT_EQ(0, main[0].get_index());  // by slot
  EXPECT_EQ(3, main[1].get_index());
  // The extra tab's, in a second list.
  EXPECT_EQ(Reply::PLATINUM, shown[1]->get_reply());
  ASSERT_EQ(1u, shown[1]->get_items().size());
  EXPECT_EQ(125, shown[1]->get_items()[0].get_index());
  EXPECT_EQ(7u, b.count_at(b.bank().items[0]));

  // Open again: already held, only shown.
  b.clear();
  b.open();
  EXPECT_EQ(std::vector<Reply>{Reply::SHOW_DATA}, b.replies());
  EXPECT_EQ(1, b.claims);
}

TEST(Bank, AnEmptyBankSendsNoExtraTab) {
  Banked b;
  b.open();
  EXPECT_EQ(std::vector<Reply>{Reply::INIT_DATA}, b.replies());
}

TEST(Bank, HeldByAnotherCharacterOrNotLoaded) {
  Banked held;
  held.kept.reset();
  held.open();
  EXPECT_TRUE(held.replies().empty());
  ASSERT_EQ(1u, held.got<SrvWhisperChat>().size());
  EXPECT_FALSE(held.registry.all_of<Component::Bank>(held.me));

  Banked failing;
  failing.failing = true;
  failing.open();
  EXPECT_TRUE(failing.replies().empty());
  EXPECT_EQ(1u, failing.got<SrvWhisperChat>().size());
  // It can be opened again.
  failing.failing = false;
  failing.open();
  EXPECT_EQ(std::vector<Reply>{Reply::INIT_DATA}, failing.replies());
}

TEST(Bank, APasswordKeepsItLocked) {
  Banked b;
  b.kept->password = Items::hash_password("letmein");
  b.kept->money = 9;
  b.open();
  EXPECT_EQ(std::vector<Reply>{Reply::NEED_PASSWORD}, b.replies());
  EXPECT_FALSE(b.bank().open);
  b.clear();
  b.open("wrong");
  EXPECT_EQ(std::vector<Reply>{Reply::INVALID_PASSWORD}, b.replies());
  // Locked, nothing moves.
  b.clear();
  Items::bank_move_money(*b.es, b.me, CliBankMoveMoney::create(CliBankMoveMoney::BANK_TO_INVENTORY, 9));
  EXPECT_TRUE(b.got<SrvBankMoveMoney>().empty());
  b.open("letmein");
  EXPECT_EQ(std::vector<Reply>{Reply::INIT_DATA}, b.replies());
  EXPECT_EQ(1, b.claims);
}

TEST(Bank, FiveWrongInARowWaitAMinute) {
  Banked b;
  b.kept->password = Items::hash_password("letmein");
  b.open();
  for (int i = 0; i < 5; ++i) b.open("wrong");
  b.clear();
  b.open("letmein");
  EXPECT_EQ(std::vector<Reply>{Reply::INVALID_PASSWORD}, b.replies());
  b.now += Items::wrong_wait;
  b.clear();
  b.open("letmein");
  EXPECT_EQ(std::vector<Reply>{Reply::INIT_DATA}, b.replies());
}

TEST(Bank, ChangingThePasswordOfAnOpenBank) {
  Banked b;
  b.list(CliBankListReq::CHANGE_PASSWORD, "new");  // not open: nothing
  EXPECT_TRUE(b.replies().empty());
  b.open();
  b.clear();
  b.list(CliBankListReq::CHANGE_PASSWORD, "has space");  // not allowed
  EXPECT_TRUE(b.replies().empty());
  b.list(CliBankListReq::CHANGE_PASSWORD, "s3cret!");
  EXPECT_EQ(std::vector<Reply>{Reply::CHANGED_PASSWORD}, b.replies());
  ASSERT_TRUE(b.bank().password);
  EXPECT_TRUE(Items::password_matches("s3cret!", *b.bank().password));
  // Another change right away is ignored: hashing takes a while.
  b.clear();
  b.list(CliBankListReq::CHANGE_PASSWORD, "other");
  EXPECT_TRUE(b.replies().empty());
  b.now += Items::change_every;
  b.list(CliBankListReq::CHANGE_PASSWORD);  // none: cleared
  EXPECT_EQ(std::vector<Reply>{Reply::CLEARED_PASSWORD}, b.replies());
  EXPECT_FALSE(b.bank().password);
}

TEST(Bank, DepositsForAFee) {
  Banked b;
  b.open();
  b.clear();
  const auto item = put(b.registry, b.me, bag, sword);
  b.deposit(bag, sword);
  const auto moved = b.got<SrvBankMoveItem>();
  ASSERT_EQ(1u, moved.size());
  EXPECT_EQ(bag, moved[0]->get_inventory_index());
  EXPECT_EQ(0, moved[0]->get_bank_index());
  EXPECT_EQ(1000 - 7, moved[0]->get_money());
  EXPECT_EQ(1000 - 7, b.zuly());
  EXPECT_EQ(item, b.bank().items[0]);
  EXPECT_TRUE(at(b.registry, b.me, bag) == entt::null);
  EXPECT_EQ(sword.id, moved[0]->get_bank_item().get_header().get_id());
}

TEST(Bank, StacksJoinAndPartsSplit) {
  Banked b;
  b.kept->items = {stored(5, potion, 10)};
  b.open();
  b.clear();
  const auto potions = put(b.registry, b.me, consumables, potion);
  b.registry.get<Component::Item>(potions).count = 30;
  b.deposit(consumables, potion, 20);
  EXPECT_EQ(1000 - 2 * 2 * 20, b.zuly());
  EXPECT_EQ(10u, b.count_at(at(b.registry, b.me, consumables)));
  EXPECT_EQ(30u, b.count_at(b.bank().items[5]));
  // To the extra tab: a stack anywhere before its end still takes it.
  b.deposit(consumables, potion, 5, 1);
  EXPECT_EQ(35u, b.count_at(b.bank().items[5]));
  // Back: onto the bag's stack.
  b.withdraw(5, potion, 35);
  EXPECT_EQ(40u, b.count_at(at(b.registry, b.me, consumables)));
  EXPECT_TRUE(b.bank().items[5] == entt::null);
}

TEST(Bank, TheExtraTabStartsAt120) {
  Banked b;
  b.open();
  put(b.registry, b.me, bag, sword);
  b.deposit(bag, sword, 1, 1);
  EXPECT_FALSE(b.bank().items[120] == entt::null);
}

TEST(Bank, RefusedDeposits) {
  Banked b;
  b.open();
  put(b.registry, b.me, bag, bound);
  put(b.registry, b.me, bag + 1, marked);
  put(b.registry, b.me, 7, sword);  // worn
  put(b.registry, b.me, bag + 2, sword);
  b.clear();
  b.deposit(bag, bound);          // not to be kept
  b.deposit(7, sword);            // not from the bag
  b.deposit(bag + 2, potion);     // not what the slot holds
  b.deposit(bag + 3, sword);      // nothing there
  EXPECT_TRUE(b.got<SrvBankMoveItem>().empty());
  b.registry.get<Component::Inventory>(b.me).zuly = 6;
  b.deposit(bag + 2, sword);  // the fee is 7
  EXPECT_TRUE(b.got<SrvBankMoveItem>().empty());
  b.registry.get<Component::Inventory>(b.me).zuly = 1000;
  b.deposit(bag + 1, marked);  // marked for keeping
  EXPECT_EQ(1u, b.got<SrvBankMoveItem>().size());
}

TEST(Bank, AFullBankKeepsTheItemWhereItWas) {
  Banked b;
  for (uint16_t slot = 0; slot < 120; ++slot) b.kept->items.push_back(stored(slot, sword));
  b.open();
  b.clear();
  const auto item = put(b.registry, b.me, bag, sword);
  b.deposit(bag, sword);
  const auto moved = b.got<SrvBankMoveItem>();
  ASSERT_EQ(1u, moved.size());
  EXPECT_EQ(-1, moved[0]->get_bank_index());
  EXPECT_EQ(item, at(b.registry, b.me, bag));
  EXPECT_EQ(1000, b.zuly());  // no fee
}

TEST(Bank, WithdrawsIntoTheBag) {
  Banked b;
  b.kept->items = {stored(9, sword)};
  b.open();
  b.clear();
  b.withdraw(9, sword);
  const auto moved = b.got<SrvBankMoveItem>();
  ASSERT_EQ(1u, moved.size());
  EXPECT_EQ(bag, moved[0]->get_inventory_index());
  EXPECT_EQ(9, moved[0]->get_bank_index());
  EXPECT_EQ(0u, moved[0]->get_bank_item().get_header().get_id());  // empty now
  EXPECT_FALSE(at(b.registry, b.me, bag) == entt::null);
  EXPECT_EQ(1000, b.zuly());  // taking out is free

  // No room: it stays.
  for (size_t slot = bag; slot < bag + 30; ++slot) put(b.registry, b.me, slot, sword);
  b.bank().items[9] = b.es->create_item(sword.type, sword.id);
  b.clear();
  b.withdraw(9, sword);
  ASSERT_EQ(1u, b.got<SrvBankMoveItem>().size());
  EXPECT_EQ(-1, b.got<SrvBankMoveItem>()[0]->get_inventory_index());
  EXPECT_FALSE(b.bank().items[9] == entt::null);
}

TEST(Bank, MovesMoney) {
  Banked b;
  b.kept->money = 100;
  b.open();
  b.clear();
  Items::bank_move_money(*b.es, b.me, CliBankMoveMoney::create(CliBankMoveMoney::INVENTORY_TO_BANK, 400));
  Items::bank_move_money(*b.es, b.me, CliBankMoveMoney::create(CliBankMoveMoney::BANK_TO_INVENTORY, 50));
  Items::bank_move_money(*b.es, b.me, CliBankMoveMoney::create(CliBankMoveMoney::BANK_TO_INVENTORY, 451));  // more than kept
  Items::bank_move_money(*b.es, b.me, CliBankMoveMoney::create(CliBankMoveMoney::INVENTORY_TO_BANK, 0));
  Items::bank_move_money(*b.es, b.me, CliBankMoveMoney::create(CliBankMoveMoney::INVENTORY_TO_BANK, -5));
  const auto moved = b.got<SrvBankMoveMoney>();
  ASSERT_EQ(2u, moved.size());
  EXPECT_EQ(600, moved[0]->get_inventory());
  EXPECT_EQ(500, moved[0]->get_bank());
  EXPECT_EQ(650, moved[1]->get_inventory());
  EXPECT_EQ(450, moved[1]->get_bank());
}

TEST(Bank, SavedWithTheCharacter) {
  Banked b;
  Items::save_bank(*b.es, b.me);  // never opened: nothing to write
  EXPECT_TRUE(b.saved_by.empty());
  b.kept->password = "hash";
  b.kept->items = {stored(2, potion, 4)};
  b.open("x");  // held, though locked
  b.kept.reset();
  Items::save_bank(*b.es, b.me);
  ASSERT_EQ(std::vector<uint32_t>{501}, b.saved_by);
  ASSERT_TRUE(b.kept);
  EXPECT_EQ("hash", b.kept->password);
  ASSERT_EQ(1u, b.kept->items.size());
  EXPECT_EQ(2, b.kept->items[0].slot);
  EXPECT_EQ(potion.id, b.kept->items[0].id);
  EXPECT_EQ(4u, b.kept->items[0].item.count);
}

TEST(Bank, FeesAndKeeping) {
  EXPECT_EQ(7, Items::storage_fee(sword, 1));       // (1200 * 5 / 1000 + 1) * (0 + 1)
  EXPECT_EQ(40, Items::storage_fee(potion, 10));    // (1 + 1) * (1 + 1) * 10
  EXPECT_TRUE(Items::keepable(sword));
  EXPECT_FALSE(Items::keepable(bound));
  EXPECT_TRUE(Items::keepable(marked));
}
