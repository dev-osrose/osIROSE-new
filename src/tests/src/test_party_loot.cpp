#include "gtest/gtest.h"

#include "components/field_item.h"
#include "components/inventory.h"
#include "components/party.h"
#include "kit/loot_kit.h"
#include "srv_party_item.h"
#include "srv_set_money.h"

// A party's rights to a member's drop (CObjITEM::Check_PartyRIGHT): the
// owner's party, as it was when the monster died, shares the owner's minute.
// Money a member picks up is shared among the members here (Share_MONEY)
// unless items go in order (Give_Item2ORDER): then each page of the bag has
// its turn, the next member on this map getting it, the others told.

using namespace LootKit;
using RoseCommon::Packet::SrvPartyItem;
using RoseCommon::Packet::SrvSetMoney;

namespace {
struct PartyField : Field {
  Entity stranger = TestKit::character(*es, 503, x0, y_0);

  void party(uint8_t rule, std::initializer_list<Entity> members) {
    Component::Party party{7, 501, rule, 1, 0, 10, {}};
    for (const auto e : members) {
      const auto& info = registry.get<Component::BasicInfo>(e);
      party.members.push_back({info.charId, info.name});
    }
    for (const auto e : members) registry.emplace_or_replace<Component::Party>(e, party);
  }
  int64_t zuly(Entity e) { return registry.get<Component::Inventory>(e).zuly; }
  bool holds_stones(Entity e) {
    for (const auto held : registry.get<Component::Inventory>(e).items) {
      if (held != entt::null && registry.get<RoseCommon::ItemDef>(held).type == ItemType::ITEM_ETC) return true;
    }
    return false;
  }
  template <class Packet>
  std::vector<const Outbox::Message*> sent() {
    std::vector<const Outbox::Message*> found;
    for (const auto& m : registry.ctx<Outbox>().messages) {
      if (dynamic_cast<const Packet*>(m.packet.get())) found.push_back(&m);
    }
    return found;
  }
};

const Items::Drop money{Items::money_type, 0, 100};
}  // namespace

TEST(PartyLoot, TheOwnersPartySharesItsMinute) {
  PartyField f;
  f.party(0, {f.me, f.other});
  const auto field = f.lay(stones, f.me);
  EXPECT_EQ(PickupItemResult::NOT_OWNER, f.pick(f.stranger, field));
  EXPECT_EQ(PickupItemResult::OK, f.pick(f.other, field));
  EXPECT_TRUE(f.holds_stones(f.other));
}

TEST(PartyLoot, APartyJoinedAfterTheKillHasNoRight) {
  PartyField f;
  const auto field = f.lay(stones, f.me);
  f.party(0, {f.me, f.other});
  EXPECT_EQ(PickupItemResult::NOT_OWNER, f.pick(f.other, field));
}

TEST(PartyLoot, MoneyIsSharedAmongTheMembersHere) {
  PartyField f;
  f.party(0, {f.me, f.other});
  const auto field = f.lay(money, f.me);
  Items::pickup(*f.es, f.other, f.id_of(field), t0);
  EXPECT_EQ(1000 + 51, f.zuly(f.me));  // 100 / 2 + 1 each
  EXPECT_EQ(1000 + 51, f.zuly(f.other));
  EXPECT_EQ(2u, f.sent<SrvSetMoney>().size());
  EXPECT_FALSE(f.registry.valid(field));  // gone
}

TEST(PartyLoot, ItemsInOrderGoToEachMemberInTurn) {
  PartyField f;
  f.party(0x80, {f.me, f.other});
  EXPECT_EQ(PickupItemResult::OK, f.pick(f.me, f.lay(stones, f.me)));
  EXPECT_TRUE(f.holds_stones(f.other));  // the next member's turn
  EXPECT_FALSE(f.holds_stones(f.me));
  const auto told = f.sent<SrvPartyItem>();
  ASSERT_EQ(1u, told.size());
  EXPECT_EQ(Outbox::To::Character, told[0]->to);
  EXPECT_EQ("Player501", told[0]->character);
  EXPECT_EQ(f.id_of(f.other), dynamic_cast<const SrvPartyItem&>(*told[0]->packet).get_target());

  EXPECT_EQ(PickupItemResult::OK, f.pick(f.other, f.lay(stones, f.me)));
  EXPECT_TRUE(f.holds_stones(f.me));  // then back to the first
}

TEST(PartyLoot, ATurnSkipsAMemberOnAnotherMap) {
  PartyField f;
  f.party(0x80, {f.me, f.other});
  f.registry.get<Component::Position>(f.other).map = 2;
  EXPECT_EQ(PickupItemResult::OK, f.pick(f.me, f.lay(stones, f.me)));
  EXPECT_TRUE(f.holds_stones(f.me));
}
