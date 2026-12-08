#include "gtest/gtest.h"

#include "components/basic_info.h"
#include "components/guild.h"
#include "components/position.h"
#include "entity_system.h"
#include "isc_clan.h"
#include "isc_clan_adjust.h"
#include "kit/test_kit.h"
#include "map/clan.h"
#include "outbox.h"
#include "quests/engine.h"
#include "quests/requests.h"
#include "srv_clan_command.h"
#include "srv_quest_reward_add_value.h"

// What quests see of a clan (QSD conditions 023 to 030, abilities 92 and
// 93) and do with it (rewards 020 by clan, 023 to 028, ability 92): the
// map keeps what the character server says of the clan and asks it for
// the changes (ISC_CLAN_ADJUST), which come back to every member.

using namespace QuestData;
using RoseCommon::Packet::CliQuestDataReq;
using RoseCommon::Packet::IscClan;
using RoseCommon::Packet::IscClanAdjust;
using RoseCommon::Packet::SrvClanCommand;

namespace {
std::shared_ptr<GameData> data() {
  auto d = std::const_pointer_cast<GameData>(TestKit::game_data());
  d->quests = Db::from_json(nlohmann::json::parse(R"([{"Patterns": [[
    {"Name": "level", "CheckNext": false, "Conditions": [], "Rewards": [{"Type": 23}]},
    {"Name": "money", "CheckNext": false, "Conditions": [], "Rewards": [{"Type": 24, "Op": 6, "Money": 500}]},
    {"Name": "score", "CheckNext": false, "Conditions": [], "Rewards": [{"Type": 25, "Op": 7, "Points": 20}]},
    {"Name": "skill", "CheckNext": false, "Conditions": [], "Rewards": [{"Type": 26, "Op": 1, "Skill": 3431}]},
    {"Name": "forget", "CheckNext": false, "Conditions": [], "Rewards": [{"Type": 26, "Op": 0, "Skill": 3431}]},
    {"Name": "contribution", "CheckNext": false, "Conditions": [],
     "Rewards": [{"Type": 27, "Op": 6, "Contribution": 12}]},
    {"Name": "warp", "CheckNext": false, "Conditions": [],
     "Rewards": [{"Type": 28, "Range": 1000, "Zone": 1, "X": 530000, "Y": 530000}]},
    {"Name": "team", "CheckNext": false, "Conditions": [], "Rewards": [{"Type": 20, "NumberType": 1}]},
    {"Name": "points", "CheckNext": false, "Conditions": [],
     "Rewards": [{"Type": 3, "Abilities": [{"Ability": 92, "Value": 5, "Op": 6}]}]}
  ]]}])"));
  return d;
}

class ClanQuestsTest : public ::testing::Test {
 protected:
  void SetUp() override {
    es = TestKit::entity_system(data());
    me = TestKit::character(*es, 10);
    near = TestKit::character(*es, 11, 520500, 520000);
    far = TestKit::character(*es, 12, 525000, 520000);
  }
  Registry& registry() { return es->registry(); }
  // The character server's word: `who` in the Wolves (7), at `rank`.
  void in_clan(Entity who, uint8_t rank = IscClan::JUNIOR, int32_t score = 40) {
    IscClan::ClanId id{};
    id.set_id(7).set_level(2).set_rank(static_cast<IscClan::ClanRank>(rank));
    IscClan::MyClan clan{};
    clan.set_id(id).set_score(score).set_money(900).set_member_count(3).set_contribution(25);
    IscClan::ClanSkill skill{};
    skill.set_id(3431).set_expires(0);
    clan.set_skills(skill, 0);
    Clan::isc_clan(*es, who, IscClan::create(clan, "Wolves"));
  }
  bool holds(const std::string& json) {
    QuestEngine::Context ctx;
    QuestEngine::Selection sel;
    return QuestEngine::check(registry(), me, ctx, sel, condition_from_json(nlohmann::json::parse(json)));
  }
  void ask(const char* name) {
    registry().ctx<Outbox>().messages.clear();
    QuestRequests::request(*es, me, CliQuestDataReq::create(CliQuestDataReq::TRIGGER, 0,
                                                            static_cast<int32_t>(hash(name))));
  }
  // The changes asked of the character server.
  std::vector<const IscClanAdjust*> asked() const {
    std::vector<const IscClanAdjust*> found;
    for (const auto& m : es->registry().ctx<Outbox>().messages) {
      const auto* p = dynamic_cast<const IscClanAdjust*>(m.packet.get());
      if (p && m.to == Outbox::To::CharServer && m.entity == me) found.push_back(p);
    }
    return found;
  }
  size_t sets() const {
    return std::ranges::count_if(es->registry().ctx<Outbox>().messages, [](const auto& m) {
      const auto* p = dynamic_cast<const SrvClanCommand*>(m.packet.get());
      return p && p->get_result() == SrvClanCommand::SET;
    });
  }

  std::unique_ptr<EntitySystem> es;
  Entity me = entt::null, near = entt::null, far = entt::null;
};
}  // namespace

TEST_F(ClanQuestsTest, TheMapKeepsTheClanAndShowsItOnlyWhenItLooksDifferent) {
  in_clan(me);
  const auto& guild = registry().get<Component::Guild>(me);
  EXPECT_EQ(40, guild.score);
  EXPECT_EQ(900, guild.money);
  EXPECT_EQ(3, guild.members);
  EXPECT_EQ(25, guild.contribution);
  ASSERT_EQ(1u, guild.skills.size());
  EXPECT_EQ(3431, guild.skills[0].id);
  EXPECT_EQ(1u, sets());
  registry().ctx<Outbox>().messages.clear();
  in_clan(me, IscClan::JUNIOR, 41);  // a new score: nothing others see
  EXPECT_EQ(0u, sets());
  EXPECT_EQ(41, guild.score);
  in_clan(me, IscClan::SENIOR, 41);
  EXPECT_EQ(1u, sets());
}

TEST_F(ClanQuestsTest, ClanConditionsAskWhatTheCharacterServerSaid) {
  EXPECT_TRUE(holds(R"({"Type": 23, "Registered": 0})"));
  EXPECT_FALSE(holds(R"({"Type": 24, "Position": 0, "Op": 1})"));  // in none: no clan condition holds
  EXPECT_FALSE(holds(R"({"Type": 3, "Abilities": [{"Ability": 92, "Value": 0, "Op": 1}]})"));
  in_clan(me);
  EXPECT_TRUE(holds(R"({"Type": 23, "Registered": 1})"));
  EXPECT_TRUE(holds(R"({"Type": 24, "Position": 1, "Op": 0})"));
  EXPECT_TRUE(holds(R"({"Type": 25, "Contribution": 25, "Op": 0})"));
  EXPECT_TRUE(holds(R"({"Type": 26, "Grade": 2, "Op": 0})"));
  EXPECT_FALSE(holds(R"({"Type": 26, "Grade": 3, "Op": 0})"));
  EXPECT_TRUE(holds(R"({"Type": 27, "Points": 40, "Op": 0})"));
  EXPECT_TRUE(holds(R"({"Type": 28, "Money": 900, "Op": 0})"));
  EXPECT_TRUE(holds(R"({"Type": 29, "MemberCount": 3, "Op": 0})"));
  EXPECT_TRUE(holds(R"({"Type": 30, "Skill1": 3440, "Skill2": 3430, "Op": 1})"));
  EXPECT_FALSE(holds(R"({"Type": 30, "Skill1": 3430, "Skill2": 3440, "Op": 0})"));
  EXPECT_TRUE(holds(R"({"Type": 30, "Skill1": 1, "Skill2": 2, "Op": 0})"));
  EXPECT_TRUE(holds(R"({"Type": 3, "Abilities": [{"Ability": 92, "Value": 40, "Op": 0}]})"));
  EXPECT_TRUE(holds(R"({"Type": 3, "Abilities": [{"Ability": 93, "Value": 1, "Op": 0}]})"));
}

TEST_F(ClanQuestsTest, ClanRewardsAreAskedOfTheCharacterServer) {
  ask("level");
  EXPECT_TRUE(asked().empty());  // in none: the reward fails
  in_clan(me);
  ask("level");
  ASSERT_EQ(1u, asked().size());
  EXPECT_EQ(IscClanAdjust::LEVEL, asked()[0]->get_change());

  ask("money");  // the master's only
  EXPECT_TRUE(asked().empty());
  in_clan(me, IscClan::MASTER);
  ask("money");
  ASSERT_EQ(1u, asked().size());
  EXPECT_EQ(IscClanAdjust::MONEY, asked()[0]->get_change());
  EXPECT_EQ(IscClanAdjust::ADD, asked()[0]->get_op());
  EXPECT_EQ(500, asked()[0]->get_value());

  ask("score");
  EXPECT_EQ(IscClanAdjust::SCORE, asked()[0]->get_change());
  EXPECT_EQ(IscClanAdjust::SUB, asked()[0]->get_op());
  EXPECT_EQ(20, asked()[0]->get_value());

  ask("contribution");
  EXPECT_EQ(IscClanAdjust::CONTRIBUTION, asked()[0]->get_change());
  EXPECT_EQ(12, asked()[0]->get_value());

  ask("skill");
  EXPECT_EQ(IscClanAdjust::SKILL_ADD, asked()[0]->get_change());
  EXPECT_EQ(3431, asked()[0]->get_skill());
  ask("forget");
  EXPECT_EQ(IscClanAdjust::SKILL_REMOVE, asked()[0]->get_change());
}

TEST_F(ClanQuestsTest, AbilityNinetyTwoIsTheClansScore) {
  in_clan(me);
  ask("points");
  ASSERT_EQ(1u, asked().size());
  EXPECT_EQ(IscClanAdjust::SCORE, asked()[0]->get_change());
  EXPECT_EQ(IscClanAdjust::ADD, asked()[0]->get_op());
  EXPECT_EQ(5, asked()[0]->get_value());
  EXPECT_EQ(45, registry().get<Component::Guild>(me).score);
}

TEST_F(ClanQuestsTest, AClansWarpTakesTheMembersNearAndATeamIsByTheClan) {
  in_clan(me);
  in_clan(near);
  in_clan(far);
  ask("warp");
  EXPECT_EQ(530000.f, registry().get<Component::Position>(me).x);
  EXPECT_EQ(530000.f, registry().get<Component::Position>(near).x);
  EXPECT_EQ(525000.f, registry().get<Component::Position>(far).x);

  ask("team");
  EXPECT_EQ(107, registry().get<Component::BasicInfo>(me).teamId);
}
