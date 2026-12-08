#include "gtest/gtest.h"

#include "clan_rules.h"
#include "cli_clan_chat.h"
#include "cli_clan_icon_req.h"
#include "cli_clan_icon_set.h"
#include "cli_clan_icon_timestamp.h"
#include "components/basic_info.h"
#include "components/guild.h"
#include "components/inventory.h"
#include "components/level.h"
#include "isc_clan_adjust.h"
#include "kit/test_kit.h"
#include "map/clan.h"
#include "outbox.h"
#include "packetfactory.h"
#include "srv_clan_command.h"
#include "srv_set_money.h"

// A map's side of clans: founding takes the level and the fee here (given
// back when it fails), the clan the character server says is kept and
// shown around, and in the player packets.

using namespace RoseCommon::Packet;
using Result = SrvClanCommand::ClanResult;

namespace {
class ClanMapTest : public ::testing::Test {
 protected:
  void SetUp() override {
    es = TestKit::entity_system();
    me = TestKit::character(*es, 10);
    registry().get<Component::Level>(me).level = ClanRules::found_level;
    registry().get<Component::Inventory>(me).zuly = ClanRules::found_fee + 5;
  }
  Registry& registry() { return es->registry(); }
  template <class Packet>
  std::vector<std::pair<Outbox::To, const Packet*>> sent() {
    std::vector<std::pair<Outbox::To, const Packet*>> found;
    for (const auto& m : registry().ctx<Outbox>().messages) {
      if (const auto* p = dynamic_cast<const Packet*>(m.packet.get())) found.emplace_back(m.to, p);
    }
    return found;
  }
  CliClanCommand create() {
    auto p = CliClanCommand::create(CliClanCommand::CREATE);
    p.set_mark_back(1).set_mark_center(2).set_name("Wolves").set_slogan("Howl");
    return p;
  }

  std::unique_ptr<EntitySystem> es;
  Entity me = entt::null;
};
}  // namespace

TEST_F(ClanMapTest, FoundingTakesTheFeeFromAPlayerOfTheLevel) {
  Clan::command(*es, me, create());
  EXPECT_EQ(5, registry().get<Component::Inventory>(me).zuly);
  EXPECT_TRUE(sent<SrvClanCommand>().empty());

  registry().get<Component::Inventory>(me).zuly = ClanRules::found_fee - 1;
  Clan::command(*es, me, create());
  ASSERT_EQ(1u, sent<SrvClanCommand>().size());
  EXPECT_EQ(Result::MISSING_CONDITION, sent<SrvClanCommand>()[0].second->get_result());
  EXPECT_EQ(ClanRules::found_fee - 1, registry().get<Component::Inventory>(me).zuly);

  registry().ctx<Outbox>().messages.clear();
  registry().get<Component::Inventory>(me).zuly = ClanRules::found_fee;
  registry().get<Component::Level>(me).level = ClanRules::found_level - 1;
  Clan::command(*es, me, create());
  EXPECT_EQ(1u, sent<SrvClanCommand>().size());

  registry().ctx<Outbox>().messages.clear();
  registry().get<Component::Level>(me).level = ClanRules::found_level;
  registry().get<Component::Guild>(me).id = 3;  // in a clan already
  Clan::command(*es, me, create());
  EXPECT_EQ(1u, sent<SrvClanCommand>().size());

  registry().ctx<Outbox>().messages.clear();
  Clan::command(*es, me, CliClanCommand::create(CliClanCommand::INFO));  // the world server's
  EXPECT_TRUE(registry().ctx<Outbox>().messages.empty());
}

TEST_F(ClanMapTest, TheCharacterServersClanIsKeptAndShown) {
  IscClan::ClanId id{};
  id.set_id(7).set_mark_back(1).set_mark_center(2).set_level(3).set_rank(IscClan::COMMANDER);
  IscClan::MyClan clan{};
  clan.set_id(id);
  Clan::isc_clan(*es, me, IscClan::create(clan, "Wolves"));
  const auto& guild = registry().get<Component::Guild>(me);
  EXPECT_EQ(7u, guild.id);
  EXPECT_EQ(IscClan::COMMANDER, guild.rank);
  EXPECT_EQ("Wolves", guild.name);
  const auto shown = sent<SrvClanCommand>();
  ASSERT_EQ(1u, shown.size());
  EXPECT_EQ(Outbox::To::Nearby, shown[0].first);
  EXPECT_EQ(Result::SET, shown[0].second->get_result());
  EXPECT_EQ(registry().get<Component::BasicInfo>(me).id, shown[0].second->get_object_id());
  EXPECT_EQ(7u, shown[0].second->get_clan_id().get_id());

  const auto tail = Clan::tag(registry(), me);
  ASSERT_EQ(1u, tail.size());
  EXPECT_EQ("Wolves", tail[0].get_name());
  EXPECT_EQ(3, tail[0].get_clan().get_level());

  Clan::isc_clan(*es, me, IscClan::create(IscClan::MyClan{}, ""));  // in none now
  EXPECT_EQ(0u, registry().get<Component::Guild>(me).id);
  EXPECT_TRUE(Clan::tag(registry(), me).empty());
}

TEST_F(ClanMapTest, AFailedFoundingGivesTheFeeTakenBackOnce) {
  auto refund = IscClan::create(IscClan::MyClan{}, "");
  refund.set_refund(1);
  Clan::isc_clan(*es, me, refund);  // nothing taken
  EXPECT_EQ(ClanRules::found_fee + 5, registry().get<Component::Inventory>(me).zuly);

  Clan::command(*es, me, create());
  registry().ctx<Outbox>().messages.clear();
  Clan::isc_clan(*es, me, refund);
  Clan::isc_clan(*es, me, refund);
  EXPECT_EQ(ClanRules::found_fee + 5, registry().get<Component::Inventory>(me).zuly);
  ASSERT_EQ(1u, sent<SrvSetMoney>().size());
  EXPECT_TRUE(sent<SrvClanCommand>().empty());  // the clan did not change
}

TEST(ClanPackets, TheServersReadTheClanPacketsAndMarks) {
  RoseCommon::register_recv_packets();
  std::vector<uint8_t> buffer;
  CliClanChat::create("hi").write_to_vector(buffer);
  EXPECT_NE(nullptr, RoseCommon::fetchPacket(buffer.data()));
  buffer.clear();
  CliClanCommand::create(CliClanCommand::ROSTER).write_to_vector(buffer);
  EXPECT_NE(nullptr, RoseCommon::fetchPacket(buffer.data()));
  buffer.clear();
  IscClan::create(IscClan::MyClan{}, "Wolves").write_to_vector(buffer);
  EXPECT_NE(nullptr, RoseCommon::fetchPacket(buffer.data()));
  buffer.clear();
  CliClanIconSet::create(0xBEEF, {1, 2, 3}).write_to_vector(buffer);
  const auto set = RoseCommon::fetchPacket(buffer.data());
  ASSERT_NE(nullptr, set);
  EXPECT_EQ((std::vector<uint8_t>{1, 2, 3}), dynamic_cast<const CliClanIconSet&>(*set).get_data());
  buffer.clear();
  RoseCommon::Packet::IscClanAdjust::create(RoseCommon::Packet::IscClanAdjust::SCORE).write_to_vector(buffer);
  EXPECT_NE(nullptr, RoseCommon::fetchPacket(buffer.data()));
  buffer.clear();
  CliClanIconReq::create(7).write_to_vector(buffer);
  EXPECT_NE(nullptr, RoseCommon::fetchPacket(buffer.data()));
  buffer.clear();
  CliClanIconTimestamp::create().write_to_vector(buffer);
  EXPECT_NE(nullptr, RoseCommon::fetchPacket(buffer.data()));
}
