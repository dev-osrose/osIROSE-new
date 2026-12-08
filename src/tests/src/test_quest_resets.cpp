#include "gtest/gtest.h"

#include "components/basic_info.h"
#include "components/character_graphics.h"
#include "components/hotbar.h"
#include "components/level.h"
#include "components/skills.h"
#include "components/stats.h"
#include "entity_system.h"
#include "kit/test_kit.h"
#include "outbox.h"
#include "quests/engine.h"
#include "skills/skillset.h"
#include "cli_hotbar_set_icon_req.h"
#include "srv_hotbar_set_icon_reply.h"
#include "srv_skill_learn.h"

// Quest rewards 10 and 30 (Reward_InitSTATUS, Reward_InitSKILL): a
// character's stats and skills back to the start, the points they took
// returned. The client does the same after the reply; it is told nothing.

using QuestEngine::Outcome;

namespace {
constexpr uint8_t hotbar_skill = RoseCommon::Packet::CliHotbarSetIconReq::SKILL;
constexpr uint16_t first_page_skill = 5;

std::shared_ptr<GameData> data() {
  auto d = std::const_pointer_cast<GameData>(TestKit::game_data());
  d->quests = QuestData::Db::from_json(nlohmann::json::parse(R"([{"Patterns": [[
    {"Name": "stats", "CheckNext": false, "Conditions": [], "Rewards": [{"Type": 10}]},
    {"Name": "skills", "CheckNext": false, "Conditions": [], "Rewards": [{"Type": 30}]}
  ]]}])"));
  d->starting_stats[1] = {15, 15, 15, 15, 10, 10};
  // Family 10 at levels 1 to 3 costing 1, 2 and 3 (second page), family 20
  // costing 5 (second page), and a first-page skill.
  for (const auto& [id, family, level, points, page] :
       std::initializer_list<std::tuple<uint16_t, uint16_t, uint16_t, uint16_t, uint16_t>>{
           {10, 10, 1, 1, 1}, {11, 10, 2, 2, 1}, {12, 10, 3, 3, 1}, {20, 20, 1, 5, 1}, {first_page_skill, 5, 1, 1, 0}}) {
    SkillRow r;
    r.kind = 3;
    r.family = family;
    r.level = level;
    r.points = points;
    r.page = page;
    d->skills[id] = r;
  }
  return d;
}

class QuestResets : public ::testing::Test {
 protected:
  void SetUp() override {
    es = TestKit::entity_system(data());
    me = TestKit::character(*es, 4000);
    registry().get<Component::Level>(me).level = 50;
    registry().get<Component::CharacterGraphics>(me).race = 1;
    auto& stats = registry().get<Component::Stats>(me);
    stats.str = 80;
    stats.dex = 60;
    stats.con = 40;
    registry().get<Component::BasicInfo>(me).statPoints = 3;
    registry().get<Component::BasicInfo>(me).skillPoints = 4;
  }
  Registry& registry() { return es->registry(); }
  Outcome run(const char* name) {
    registry().ctx<Outbox>().messages.clear();
    return QuestEngine::run(*es, me, QuestData::hash(name), {}).outcome;
  }
  template <class Packet>
  size_t sent() {
    return std::ranges::count_if(registry().ctx<Outbox>().messages,
                                 [](const auto& m) { return dynamic_cast<const Packet*>(m.packet.get()); });
  }

  std::unique_ptr<EntitySystem> es;
  Entity me = entt::null;
};
}  // namespace

TEST_F(QuestResets, AStatResetGivesBackThePointsOfTheLevelAndTheRaceStats) {
  EXPECT_EQ(Outcome::Success, run("stats"));
  // (49 × 74 × 0.4) + 49 × 0.8 + 0.5 = 1450.4 + 39.2 + 0.5.
  EXPECT_EQ(1490, registry().get<Component::BasicInfo>(me).statPoints);
  const auto& s = registry().get<Component::Stats>(me);
  EXPECT_EQ((std::array<uint16_t, 6>{15, 15, 15, 15, 10, 10}),
            (std::array<uint16_t, 6>{s.str, s.dex, s.int_, s.con, s.charm, s.sense}));
}

TEST_F(QuestResets, AStatResetForARaceWithNoRowFails) {
  registry().get<Component::CharacterGraphics>(me).race = 7;
  EXPECT_NE(Outcome::Success, run("stats"));
  EXPECT_EQ(3, registry().get<Component::BasicInfo>(me).statPoints);
  EXPECT_EQ(80, registry().get<Component::Stats>(me).str);
}

TEST_F(QuestResets, ASkillResetForgetsAllButTheFirstPageAndGivesBackTheirCost) {
  auto& reg = registry();
  ASSERT_TRUE(Skillset::grant(reg, me, first_page_skill));
  const auto twelve = Skillset::grant(reg, me, 12);
  ASSERT_TRUE(Skillset::grant(reg, me, 20));
  ASSERT_TRUE(twelve);
  reg.get<Component::Hotbar>(me).items[3].set_type(hotbar_skill).set_slotId(*twelve);

  EXPECT_EQ(Outcome::Success, run("skills"));
  // Levels 3, 2 and 1 of family 10 (6) and family 20 (5), on top of 4.
  EXPECT_EQ(15, reg.get<Component::BasicInfo>(me).skillPoints);
  const auto& skills = reg.get<Component::Skills>(me).skills;
  EXPECT_EQ(1, std::ranges::count_if(skills, [](const auto& s) { return s.get_id() != 0; }));
  EXPECT_EQ(first_page_skill, skills[0].get_id());
  // The icon of a forgotten skill goes; the client forgets them itself.
  EXPECT_EQ(0, reg.get<Component::Hotbar>(me).items[3].get_type());
  EXPECT_EQ(1u, sent<RoseCommon::Packet::SrvHotbarSetIconReply>());
  EXPECT_EQ(0u, sent<RoseCommon::Packet::SrvSkillLearn>());
}
