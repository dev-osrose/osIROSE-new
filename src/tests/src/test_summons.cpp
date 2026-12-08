#include "gtest/gtest.h"

#include "cmapclient.h"
#include "components/caller.h"
#include "components/level.h"
#include "components/magic.h"
#include "components/mob.h"
#include "components/position.h"
#include "components/summons.h"
#include "kit/npc_kit.h"
#include "kit/skill_kit.h"
#include "skills/cast_self.h"
#include "skills/casting.h"
#include "skills/control.h"
#include "skills/summon.h"
#include "srv_skill_cast_self.h"
#include "srv_skill_finish.h"

#include <cmath>

// Players' summons (skill type 14, CObjSUMMON): the skill's monster called
// in beside its caster, on its side, owned by it, its stats grown with the
// skill's level and the caster's, with its life time; the caster's summons
// within its limit.

using namespace RoseCommon::Packet;
namespace Kind = Effects::Kind;

namespace {
constexpr uint16_t call_wolf = 1500, wolf = 77, need = 10;
constexpr uint16_t owner_level = 40, owner_id = 4000;  // not an id the monsters get

std::shared_ptr<GameData> data() {
  auto d = SkillKit::data();
  auto s = SkillKit::row(Summon::kind);
  s.summon = wolf;
  s.costs[0] = {Battle::At::MP, 20};
  d->skills[call_wolf] = s;
  return d;
}

std::string npcs() {
  return NpcKit::row(wolf, {{"level", 5},
                            {"hp", 90},
                            {"attack", 10},
                            {"hit", 10},
                            {"def", 50},
                            {"res", 41},
                            {"avoid", 43},
                            {"need_summon_count", need}});
}

template <typename P>
std::vector<const P*> sent(Registry& registry) {
  std::vector<const P*> found;
  for (const auto& m : registry.ctx<Outbox>().messages) {
    if (const auto* p = dynamic_cast<const P*>(m.packet.get())) found.push_back(p);
  }
  return found;
}

struct Summoner {
  Summoner() {
    registry.get<Component::Level>(me).level = owner_level;
    Battle::refresh(registry, me);
    auto& magic = registry.get<Component::Magic>(me);
    magic.mp = magic.maxMp = 1000;
  }
  const Casting::Clock::time_point start = Casting::Clock::now();
  std::unique_ptr<EntitySystem> es = NpcKit::entity_system(data(), npcs());
  Registry& registry = es->registry();
  Entity me = TestKit::character(*es, owner_id);
  uint16_t slot = *Skillset::grant(registry, me, call_wolf);
  bool cast() { return SkillCast::cast_self_skill(*es, me, call_wolf, slot, start); }
  std::vector<Entity> summons() {
    std::vector<Entity> found;
    for (const auto [e, mob] : registry.view<const Component::Mob>().each()) found.push_back(e);
    return found;
  }
  uint16_t count() {
    const auto* s = registry.try_get<Component::Summons>(me);
    return s ? s->count : 0;
  }
};
}  // namespace

TEST(Summons, StatsGrowWithTheSkillAndTheOwner) {
  Component::BattleStats base;
  base.attack = 10;
  base.hit = 10;
  base.defence = 50;
  base.resistance = 41;
  base.avoid = 43;
  const auto grown = Summon::grown(base, 90, 1, 40);
  // 90 × 17 × 125 / 2600; 10 × 23 × 140 / 4000; 10 × 31 × 90 / 3200;
  // 50 × 31 × 120 / 4400; 41 × 25 × 130 / 3600; 43 × 23 × 130 / 3400.
  EXPECT_EQ(73, grown.max_hp);
  EXPECT_EQ(8, grown.stats.attack);
  EXPECT_EQ(8, grown.stats.hit);
  EXPECT_EQ(42, grown.stats.defence);
  EXPECT_EQ(37, grown.stats.resistance);
  EXPECT_EQ(37, grown.stats.avoid);
}

TEST(Summons, ASummonSkillCallsItsMonsterBesideItsCaster) {
  Summoner s;
  ASSERT_TRUE(s.cast());
  EXPECT_EQ(1u, sent<SrvSkillCastSelf>(s.registry).size());
  Casting::update(*s.es, s.start);
  const auto summons = s.summons();
  ASSERT_EQ(1u, summons.size());
  const auto pet = summons[0];
  EXPECT_EQ(wolf, s.registry.get<Component::Mob>(pet).id);
  const auto& here = s.registry.get<Component::Position>(s.me);
  const auto& at = s.registry.get<Component::Position>(pet);
  EXPECT_LE(std::abs(at.x - here.x), 150.f);
  EXPECT_LE(std::abs(at.y - here.y), 150.f);
  EXPECT_EQ(s.me, s.registry.get<Component::Caller>(pet).owner);
  EXPECT_EQ(call_wolf, s.registry.get<Component::Summoned>(pet).skill);
  EXPECT_EQ(s.registry.get<Component::BasicInfo>(s.me).teamId, s.registry.get<Component::BasicInfo>(pet).teamId);
  EXPECT_EQ(owner_level, s.registry.get<Component::Level>(pet).level);
  EXPECT_EQ(73, s.registry.get<Component::Life>(pet).maxHp);
  EXPECT_EQ(73, s.registry.get<Component::Life>(pet).hp);
  EXPECT_TRUE(Control::has_state(s.registry, pet, Kind::LAST_LASTING));
  EXPECT_EQ(need, s.count());
  EXPECT_EQ(1u, sent<SrvSkillFinish>(s.registry).size());
  // Its char packet names its owner and the skill after the states.
  const auto shown = CMapClient::create_srv_mob_char(*s.es, pet);
  EXPECT_EQ(std::vector<uint16_t>{s.registry.get<Component::BasicInfo>(s.me).id}, shown.get_summonOwner());
  EXPECT_EQ(std::vector<int16_t>{call_wolf}, shown.get_summonSkill());
}

TEST(Summons, NotOverTheLimit) {
  Summoner s;
  s.registry.emplace<Component::Summons>(s.me, uint16_t{Summon::limit - need + 1});
  const auto mp = s.registry.get<Component::Magic>(s.me).mp;
  EXPECT_FALSE(s.cast());
  EXPECT_EQ(mp, s.registry.get<Component::Magic>(s.me).mp);
  s.registry.get<Component::Summons>(s.me).count = Summon::limit - need;
  EXPECT_TRUE(s.cast());
}

TEST(Summons, AWildMonstersCharPacketHasNoOwner) {
  Summoner s;
  const auto wild = s.es->spawn_mob(wolf, 1, 520000, 520000);
  const auto shown = CMapClient::create_srv_mob_char(*s.es, wild);
  EXPECT_TRUE(shown.get_summonOwner().empty());
  EXPECT_TRUE(shown.get_summonSkill().empty());
}
