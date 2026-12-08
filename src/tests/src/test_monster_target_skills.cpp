#include "gtest/gtest.h"

#include "components/destination.h"
#include "components/states.h"
#include "components/target.h"
#include "kit/ai_kit.h"
#include "kit/skill_kit.h"
#include "skills/casting.h"
#include "skills/control.h"
#include "skills/monster_cast.h"
#include "srv_skill_cancel.h"
#include "srv_skill_cast_target.h"
#include "srv_skill_damage.h"
#include "srv_skill_effect.h"
#include "srv_skill_finish.h"
#include "srv_skill_start.h"

// Monsters casting skills on others from their AI scripts: the walk into
// reach (no cost), PAKWC_SKILL_START, the landing by the skill's filter,
// and what they do after.

using namespace RoseCommon::Packet;
using namespace std::chrono_literals;
namespace Kind = Effects::Kind;

namespace {
constexpr uint16_t monster_id = 900, other_id = 901, npc = 1, player_id = 2;
constexpr uint16_t strike = 2100, slow_down = 2101, short_strike = 2102, rally = 2103;
constexpr int8_t cast1 = 6;
constexpr uint16_t filter_enemy = 5, filter_ally = 3;

std::shared_ptr<GameData> data(const std::string& ai) {
  auto d = SkillKit::data();
  if (!ai.empty()) d->ai = Ai::scripts_from_json(nlohmann::json::parse(ai));
  auto s = SkillKit::row(3);  // a weapon skill
  s.target_filter = filter_enemy;
  s.range = 1000;
  s.power = 150;
  s.damage_type = 1;
  s.after = Casting::after_restore;
  d->skills[strike] = s;
  auto w = SkillKit::row(9);  // a debuff
  w.target_filter = filter_enemy;
  w.range = 1000;
  w.harm = true;
  w.states[0] = SkillKit::slow;
  w.duration = 30;
  w.changes[0] = {Battle::At::SPEED, 50, 0};
  d->skills[slow_down] = w;
  auto n = s;
  n.range = 200;
  d->skills[short_strike] = n;
  auto r = SkillKit::row(GameData::Skill::self_duration);  // a buff for the allies around
  r.target_filter = filter_ally;
  r.scope = 600;
  r.states[0] = SkillKit::attack_up;
  r.duration = 30;
  r.changes[0] = {Battle::At::ATTACK, 20, 0};
  d->skills[rally] = r;
  d->motions.npc[{npc, cast1}] = {30, 30};  // a second
  return d;
}

struct Fight {
  explicit Fight(const std::string& ai = "") : es(TestKit::entity_system(data(ai))) {
    if (!ai.empty()) Systems::Ai::awaken(registry, mob, 1, start, AiKit::fixed(1));
    auto& stats = registry.get<Component::BattleStats>(mob);
    stats.hit = 1000;
    stats.attack = 200;
    auto& life = registry.get<Component::Life>(player);
    life.hp = life.maxHp = 10000;
    registry.emplace<Component::Target>(mob, player);
  }
  const Casting::Clock::time_point start = Casting::Clock::now();
  std::unique_ptr<EntitySystem> es;
  Registry& registry = es->registry();
  Entity mob = AiKit::monster(registry, monster_id, 520000, 520000, 10, 1000);
  Entity player = TestKit::character(*es, player_id, 520300, 520000);
  void cast(uint16_t skill, Entity on, int8_t motion = cast1) {
    MonsterCast::perform(registry, mob, on, skill, motion, start);
  }
  void tick(std::chrono::milliseconds after) { Casting::update(*es, start + after); }
  template <typename P>
  std::vector<const P*> sent() {
    std::vector<const P*> found;
    for (const auto& m : registry.ctx<Outbox>().messages) {
      if (const auto* p = dynamic_cast<const P*>(m.packet.get())) found.push_back(p);
    }
    return found;
  }
};
}  // namespace

TEST(MonsterTargetSkills, AWeaponSkillIsShownWithItsMotionStartedThenHits) {
  Fight f;
  f.cast(strike, f.player);
  const auto shown = f.sent<SrvSkillCastTarget>();
  ASSERT_EQ(1u, shown.size());
  EXPECT_EQ(monster_id, shown[0]->get_source());
  EXPECT_EQ(player_id, shown[0]->get_target());
  EXPECT_EQ(std::vector<int8_t>{cast1}, shown[0]->get_motion());
  f.tick(0ms);
  EXPECT_EQ(1u, f.sent<SrvSkillStart>().size());
  EXPECT_TRUE(f.sent<SrvSkillDamage>().empty());  // its motion first
  f.tick(1s);
  EXPECT_EQ(1u, f.sent<SrvSkillDamage>().size());
  EXPECT_LT(f.registry.get<Component::Life>(f.player).hp, 10000);
  EXPECT_EQ(1u, f.sent<SrvSkillFinish>().size());
  // After 2: back to the attack.
  ASSERT_TRUE(f.registry.all_of<Component::Target>(f.mob));
  EXPECT_EQ(f.player, f.registry.get<Component::Target>(f.mob).target);
}

TEST(MonsterTargetSkills, ADebuffLandsOnThePlayer) {
  Fight f;
  f.cast(slow_down, f.player);
  f.tick(0ms);
  f.tick(1s);
  EXPECT_TRUE(Control::has_state(f.registry, f.player, Kind::DEC_MOVE_SPEED));
  EXPECT_EQ(1u, f.sent<SrvSkillEffect>().size());
}

TEST(MonsterTargetSkills, ATargetGoneMidCastIsCancel3) {
  Fight f;
  f.cast(strike, f.player);
  f.tick(0ms);
  f.registry.get<Component::Life>(f.player).hp = 0;
  f.tick(1s);
  const auto canceled = f.sent<SrvSkillCancel>();
  ASSERT_EQ(1u, canceled.size());
  EXPECT_EQ(SrvSkillCancel::TARGET_NOT_FOUND, canceled[0]->get_result());
}

TEST(MonsterTargetSkills, OneAtATimeAndNotOnTheHidden) {
  Fight f;
  f.cast(strike, f.player);
  f.cast(slow_down, f.player);
  EXPECT_EQ(1u, f.sent<SrvSkillCastTarget>().size());
  Fight g;
  Effects::apply(g.registry.get_or_emplace<Component::States>(g.player), Kind::DISGUISE, false,
                 {1, 1, 0, g.start + 1h});
  g.cast(strike, g.player);
  EXPECT_TRUE(g.sent<SrvSkillCastTarget>().empty());
}

TEST(MonsterTargetSkills, AShortSkillWalksIntoReachFirst) {
  Fight f;
  f.cast(short_strike, f.player);
  f.tick(0ms);
  EXPECT_TRUE(f.sent<SrvSkillStart>().empty());
  ASSERT_TRUE(f.registry.all_of<Component::Destination>(f.mob));
  EXPECT_FLOAT_EQ(520300, f.registry.get<Component::Destination>(f.mob).x);
}

TEST(MonsterTargetSkills, ATargetKindCastOnItselfReachesNoOne) {
  Fight f;
  f.cast(strike, f.mob, 0);  // motion 0: at once
  f.tick(0ms);
  f.tick(50ms);
  EXPECT_EQ(1000, f.registry.get<Component::Life>(f.mob).hp);
  EXPECT_TRUE(f.sent<SrvSkillDamage>().empty());
  EXPECT_EQ(1u, f.sent<SrvSkillFinish>().size());  // it still finishes
}

TEST(MonsterTargetSkills, ABuffForAlliesReachesTheMonsterBesideIt) {
  Fight f;
  const auto other = AiKit::monster(f.registry, other_id, 520200, 520000);
  f.cast(rally, f.mob);
  f.tick(1s);
  EXPECT_TRUE(Control::has_state(f.registry, f.mob, Kind::INC_ATTACK));
  EXPECT_TRUE(Control::has_state(f.registry, other, Kind::INC_ATTACK));
  EXPECT_FALSE(Control::has_state(f.registry, f.player, Kind::INC_ATTACK));
}

TEST(MonsterTargetSkills, WhileItCastsItsScriptOnlyChangesVariables) {
  const auto attack_and_count = R"([{"Type": "AttackTargetCharacter"},
      {"Type": "SetAIVariable", "Variable": 0, "Value": 1, "Operator": "Set"}])";
  Fight f(AiKit::script(AiKit::pattern("Damaged", "[]", attack_and_count)));
  f.cast(strike, f.player);
  f.tick(0ms);  // started
  ASSERT_TRUE(Casting::is_casting(f.registry, f.mob));
  Systems::Ai::react(f.registry, f.mob, Systems::Ai::Event::Damaged, f.player, 10, f.start, AiKit::fixed(1));
  EXPECT_FALSE(f.registry.all_of<Component::Target>(f.mob));
  EXPECT_EQ(1, AiKit::var0(f.registry, f.mob));
}

TEST(MonsterTargetSkills, AnotherCommandCallsOffOneNotStarted) {
  Fight f(AiKit::script(AiKit::pattern("Damaged", "[]", R"([{"Type": "AttackTargetCharacter"}])")));
  f.cast(short_strike, f.player);
  f.tick(0ms);  // walking into reach
  ASSERT_TRUE(Casting::is_pending(f.registry, f.mob));
  Systems::Ai::react(f.registry, f.mob, Systems::Ai::Event::Damaged, f.player, 10, f.start, AiKit::fixed(1));
  EXPECT_FALSE(f.registry.all_of<Component::Casting>(f.mob));
  EXPECT_TRUE(f.registry.all_of<Component::Target>(f.mob));
}
