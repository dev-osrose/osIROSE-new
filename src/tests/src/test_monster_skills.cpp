#include "gtest/gtest.h"

#include "components/states.h"
#include "components/target.h"
#include "kit/ai_kit.h"
#include "kit/skill_kit.h"
#include "skills/casting.h"
#include "skills/control.h"
#include "srv_skill_cast_self.h"
#include "srv_skill_damage.h"
#include "srv_skill_effect.h"
#include "srv_skill_finish.h"

// Monsters casting skills on themselves from their AI scripts (PerformSkill)
// and checking states (CheckMagicStatus).

using namespace RoseCommon::Packet;
using namespace std::chrono_literals;
using Systems::Ai::Event;
namespace Kind = Effects::Kind;

namespace {
constexpr uint16_t monster_id = 900, npc = 1;
constexpr uint16_t buff = 2000, whirl = 2001;
constexpr int8_t cast1 = 6;  // the NPC motion Cast1
constexpr uint16_t near_id = 2, far_id = 3;

std::string perform(uint16_t skill, const char* target = "Self", int motion = cast1) {
  return R"([{"Type": "PerformSkill", "Target": ")" + std::string(target) + R"(", "Skill": )" +
         std::to_string(skill) + R"(, "Motion": )" + std::to_string(motion) + "}]";
}

std::string magic_status(bool target, const char* status, bool is_true) {
  return R"([{"Type": "CheckMagicStatus", "CheckTarget": )" + std::string(target ? "true" : "false") +
         R"(, "Status": ")" + status + R"(", "IsTrue": )" + (is_true ? "true" : "false") + "}]";
}

std::shared_ptr<GameData> data(const std::string& stop_conditions, const std::string& stop_actions) {
  auto d = SkillKit::data();
  auto b = SkillKit::row(GameData::Skill::self_duration);
  b.states[0] = SkillKit::attack_up;
  b.duration = 30;
  b.changes[0] = {Battle::At::ATTACK, 20, 0};
  b.target_filter = 0;
  d->skills[buff] = b;
  auto w = SkillKit::row(17);  // damage around itself
  w.target_filter = 5;
  w.scope = 600;
  w.power = 150;
  w.damage_type = 1;
  d->skills[whirl] = w;
  d->motions.npc[{npc, cast1}] = {30, 30};  // a second at speed 100
  d->ai = Ai::scripts_from_json(
      nlohmann::json::parse(AiKit::script(AiKit::pattern("Stop", stop_conditions, stop_actions))));
  return d;
}

struct Lair {
  explicit Lair(std::shared_ptr<GameData> d) : es(TestKit::entity_system(std::move(d))) {
    Systems::Ai::awaken(registry, mob, 1, start, AiKit::fixed(1));
    auto& stats = registry.get<Component::BattleStats>(mob);
    stats.hit = 1000;
    stats.attack = 200;
  }
  const Casting::Clock::time_point start = Casting::Clock::now();
  std::unique_ptr<EntitySystem> es;
  Registry& registry = es->registry();
  Entity mob = AiKit::monster(registry, monster_id, 520000, 520000, 10, 1000);
  void stop() { Systems::Ai::react(registry, mob, Event::Stop, entt::null, 0, start, AiKit::fixed(1)); }
  void tick(std::chrono::milliseconds after) { Casting::update(*es, start + after); }
  void put(Entity on, uint16_t kind) {
    Effects::apply(registry.get_or_emplace<Component::States>(on), kind, false, {1, 1, 10, start + 1h});
  }
  template <typename P>
  size_t count() {
    return std::ranges::count_if(registry.ctx<Outbox>().messages,
                                 [](const auto& m) { return dynamic_cast<const P*>(m.packet.get()) != nullptr; });
  }
};
}  // namespace

TEST(MonsterSkills, TheScriptsReadPerformSkillAndCheckMagicStatus) {
  const auto scripts = Ai::scripts_from_json(nlohmann::json::parse(
      AiKit::script(AiKit::pattern("Stop", magic_status(true, "Bad", false), perform(2937, "TargetCharacter", 8)))));
  const auto& rule = scripts.at(1).on(Event::Stop).at(0);
  const auto& c = rule.conditions.at(0);
  EXPECT_EQ(Ai::Condition::Type::CheckMagicStatus, c.type);
  EXPECT_TRUE(c.check_target);
  EXPECT_EQ(Ai::MagicStatus::Bad, c.status);
  EXPECT_FALSE(c.is_true);
  const auto& a = rule.actions.at(0);
  EXPECT_EQ(Ai::Action::Type::PerformSkill, a.type);
  EXPECT_EQ(Ai::SkillTarget::Target, a.skill_target);
  EXPECT_EQ(2937, a.skill);
  EXPECT_EQ(8, a.motion);
}

TEST(MonsterSkills, CheckMagicStatusOnItselfOrItsTarget) {
  const auto holds = [](bool target, const char* status, bool is_true, uint16_t on_me, uint16_t on_it) {
    Lair l(data(magic_status(target, status, is_true), AiKit::set_var0));
    const auto player = TestKit::character(*l.es, near_id, 520300, 520000);
    l.registry.emplace<Component::Target>(l.mob, player);
    if (on_me) l.put(l.mob, on_me);
    if (on_it) l.put(player, on_it);
    l.stop();
    return AiKit::var0(l.registry, l.mob) == 1;
  };
  EXPECT_TRUE(holds(false, "Bad", true, Kind::DEC_MOVE_SPEED, 0));
  EXPECT_TRUE(holds(false, "Either", true, Kind::DEC_MOVE_SPEED, 0));
  EXPECT_FALSE(holds(false, "Good", true, Kind::DEC_MOVE_SPEED, 0));
  EXPECT_TRUE(holds(false, "Good", false, Kind::DEC_MOVE_SPEED, 0));
  EXPECT_TRUE(holds(true, "Good", true, 0, Kind::INC_ATTACK));
  EXPECT_FALSE(holds(true, "Good", true, Kind::INC_ATTACK, 0));
  // Without a target it does not hold.
  Lair l(data(magic_status(true, "Good", false), AiKit::set_var0));
  l.stop();
  EXPECT_EQ(0, AiKit::var0(l.registry, l.mob));
}

TEST(MonsterSkills, ASelfBuffShowsItsMotionAndLandsWhenItIsOver) {
  Lair l(data("[]", perform(buff)));
  l.stop();
  ASSERT_EQ(1u, l.count<SrvSkillCastSelf>());
  const auto* shown = dynamic_cast<const SrvSkillCastSelf*>(l.registry.ctx<Outbox>().messages.back().packet.get());
  EXPECT_EQ(monster_id, shown->get_target());
  EXPECT_EQ(std::vector<int8_t>{cast1}, shown->get_motion());
  l.tick(900ms);
  EXPECT_FALSE(Control::has_state(l.registry, l.mob, Kind::INC_ATTACK));
  l.tick(1s);
  EXPECT_TRUE(Control::has_state(l.registry, l.mob, Kind::INC_ATTACK));
  EXPECT_EQ(1u, l.count<SrvSkillEffect>());
  EXPECT_EQ(1u, l.count<SrvSkillFinish>());
}

TEST(MonsterSkills, ASelfAreaHitsThePlayersAround) {
  Lair l(data("[]", perform(whirl)));
  const auto near = TestKit::character(*l.es, near_id, 520300, 520000);
  const auto far = TestKit::character(*l.es, far_id, 521500, 520000);
  l.stop();
  l.tick(1s);
  EXPECT_LT(l.registry.get<Component::Life>(near).hp, 100);
  EXPECT_EQ(100, l.registry.get<Component::Life>(far).hp);
  EXPECT_EQ(1000, l.registry.get<Component::Life>(l.mob).hp);
  EXPECT_EQ(1u, l.count<SrvSkillDamage>());
}

TEST(MonsterSkills, SilencedOrAsleepItDoesNotCast) {
  for (const auto kind : {Kind::DUMB, Kind::SLEEP, Kind::FAINTING}) {
    Lair l(data("[]", perform(buff)));
    l.put(l.mob, kind);
    l.stop();
    EXPECT_EQ(0u, l.count<SrvSkillCastSelf>()) << kind;
  }
}

TEST(MonsterSkills, NotWhileItCasts) {
  Lair l(data("[]", perform(buff)));
  l.stop();
  l.stop();
  EXPECT_EQ(1u, l.count<SrvSkillCastSelf>());
}
