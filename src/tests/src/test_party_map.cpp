#include "gtest/gtest.h"

#include "cli_party_req.h"
#include "combat/experience.h"
#include "components/basic_info.h"
#include "components/life.h"
#include "components/party.h"
#include "entity_system.h"
#include "isc_party.h"
#include "kit/test_kit.h"
#include "map/party.h"
#include "outbox.h"
#include "srv_party_member_update.h"
#include "srv_party_reply.h"

// A map's side of parties: the party the character server says a member is
// in (ISC_PARTY) kept on it, the other members told of it when it comes to
// the map or into the party, an invite of a dead player answered here.

using namespace RoseCommon::Packet;

namespace {
IscParty party_of(uint32_t id, std::vector<std::pair<uint32_t, std::string>> members, uint8_t rule = 0) {
  std::vector<IscParty::Member> rows;
  for (const auto& [char_id, name] : members) {
    IscParty::Member row;
    row.set_char_id(char_id).set_name(name);
    rows.push_back(row);
  }
  return IscParty::create(id, members.empty() ? 0 : members.front().first, rule, 3, 120, 10, rows);
}

class PartyMapTest : public ::testing::Test {
 protected:
  void SetUp() override {
    es = TestKit::entity_system();
    me = TestKit::character(*es, 10);
    other = TestKit::character(*es, 11);
  }
  Registry& registry() { return es->registry(); }
  std::vector<const Outbox::Message*> sent() {
    std::vector<const Outbox::Message*> found;
    for (const auto& m : registry().ctx<Outbox>().messages) found.push_back(&m);
    return found;
  }

  std::unique_ptr<EntitySystem> es;
  Entity me = entt::null;
  Entity other = entt::null;
};
}  // namespace

TEST_F(PartyMapTest, TheCharacterServersPartyIsKeptOnTheMember) {
  Party::isc_party(*es, me, party_of(7, {{10, "Player10"}, {30, "Far"}}, 0x80));
  const auto* party = registry().try_get<Component::Party>(me);
  ASSERT_NE(nullptr, party);
  EXPECT_EQ(7u, party->id);
  EXPECT_EQ(10u, party->leader);
  EXPECT_EQ(0x80, party->rule);
  EXPECT_EQ(3, party->level);
  EXPECT_EQ(120u, party->exp);
  EXPECT_EQ(10, party->average_level);
  ASSERT_EQ(2u, party->members.size());
  EXPECT_EQ("Far", party->members[1].name);

  Party::isc_party(*es, me, party_of(0, {}));
  EXPECT_FALSE(registry().all_of<Component::Party>(me));
}

TEST_F(PartyMapTest, TheOthersAreToldOfAMemberNewToTheMapOrParty) {
  registry().get<Component::Life>(me).hp = 60;
  Party::isc_party(*es, me, party_of(7, {{10, "Player10"}, {30, "Far"}}));
  std::vector<const Outbox::Message*> told;
  for (const auto* m : sent()) {
    if (dynamic_cast<const SrvPartyMemberUpdate*>(m->packet.get())) told.push_back(m);
  }
  ASSERT_EQ(1u, told.size());  // not itself
  EXPECT_EQ(Outbox::To::Character, told[0]->to);
  EXPECT_EQ("Far", told[0]->character);
  const auto& row = dynamic_cast<const SrvPartyMemberUpdate&>(*told[0]->packet).get_member();
  EXPECT_EQ(10u, row.get_tag());
  EXPECT_EQ(registry().get<Component::BasicInfo>(me).id, row.get_id());
  EXPECT_EQ(60u, row.get_hp());
  EXPECT_EQ(100u, row.get_max_hp());
  EXPECT_EQ("Player10", row.get_name());

  // The same party again (a new rule): nothing new to tell.
  registry().ctx<Outbox>().messages.clear();
  Party::isc_party(*es, me, party_of(7, {{10, "Player10"}, {30, "Far"}}, 0x01));
  EXPECT_TRUE(sent().empty());
}

TEST_F(PartyMapTest, AnInviteOfADeadPlayerIsAnsweredBusy) {
  registry().get<Component::Life>(other).hp = 0;
  Party::request(*es, me, CliPartyReq::create(CliPartyReq::CREATE, registry().get<Component::BasicInfo>(other).id));
  ASSERT_EQ(1u, sent().size());
  const auto* reply = dynamic_cast<const SrvPartyReply*>(sent()[0]->packet.get());
  ASSERT_NE(nullptr, reply);
  EXPECT_EQ(SrvPartyReply::BUSY, reply->get_type());
}

TEST_F(PartyMapTest, AMemberUpALevelIsShownToTheOthers) {
  Party::isc_party(*es, me, party_of(7, {{10, "Player10"}, {30, "Far"}}));
  registry().ctx<Outbox>().messages.clear();
  Battle::earn(*es, me, 1'000'000, 0);
  bool told = false;
  for (const auto* m : sent()) {
    told |= m->to == Outbox::To::Character && m->character == "Far" &&
            dynamic_cast<const SrvPartyMemberUpdate*>(m->packet.get());
  }
  EXPECT_TRUE(told);
}
