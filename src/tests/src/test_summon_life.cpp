#include "gtest/gtest.h"

#include "combat/combat.h"
#include "combat/death.h"
#include "components/caller.h"
#include "components/combat.h"
#include "components/inventory.h"
#include "components/level.h"
#include "components/magic.h"
#include "components/mob.h"
#include "components/summons.h"
#include "kit/ai_kit.h"
#include "kit/item_kit.h"
#include "kit/npc_kit.h"
#include "kit/skill_kit.h"
#include "skills/cast_self.h"
#include "skills/casting.h"
#include "skills/summon.h"
#include "skills/summon_life.h"

// A summon's life (CObjSUMMON): its life time takes 5 HP a second until it
// dies by its own hand, or its script ends it (CommitSuicide); its death
// gives nothing and frees its share of its owner's limit; its damage counts
// half for its owner; its script may give its owner an item.

using namespace std::chrono_literals;
using Systems::Ai::Event;

namespace {
constexpr uint16_t owner_id = 4000, call_wolf = 1500, wolf = 77, prey = 78, need = 10, prey_id = 900;
constexpr int32_t drain = 5;
constexpr uint8_t gift_type = 10;
constexpr uint16_t gift_id = 30;

std::shared_ptr<GameData> data(const std::string& wolf_script) {
  auto d = SkillKit::data();
  auto s = SkillKit::row(Summon::kind);
  s.summon = wolf;
  d->skills[call_wolf] = s;
  auto& life_time = d->statuses[Summon::life_time_status];
  life_time.type = Effects::Kind::LAST_LASTING;
  life_time.apply = {{Battle::At::HP, drain}};
  d->items[{gift_type, gift_id}] = ItemKit::def(static_cast<RoseCommon::ItemType>(gift_type), 0, gift_id);
  if (!wolf_script.empty()) d->ai = Ai::scripts_from_json(nlohmann::json::parse(wolf_script));
  return d;
}

std::string npcs() {
  return NpcKit::row(wolf, {{"level", 5}, {"hp", 90}, {"need_summon_count", need}, {"give_exp", 10}}) +
         NpcKit::row(prey, {{"level", 5}, {"hp", 200}, {"give_exp", 10}});
}

struct Pet {
  explicit Pet(const std::string& wolf_script = "") : es(NpcKit::entity_system(data(wolf_script), npcs())) {
    registry.get<Component::Level>(me).level = 40;
    Battle::refresh(registry, me);
    auto& magic = registry.get<Component::Magic>(me);
    magic.mp = magic.maxMp = 1000;
    const auto slot = *Skillset::grant(registry, me, call_wolf);
    if (!SkillCast::cast_self_skill(*es, me, call_wolf, slot, Casting::Clock::now())) throw std::logic_error("no cast");
    for (const auto [e, mob] : registry.view<const Component::Mob>().each()) pet = e;
    if (!wolf_script.empty()) Systems::Ai::awaken(registry, pet, 1, AiKit::t0, AiKit::fixed(1));
  }
  std::unique_ptr<EntitySystem> es;
  Registry& registry = es->registry();
  Entity me = TestKit::character(*es, owner_id);
  Entity pet = entt::null;
  int32_t& hp(Entity e) { return registry.get<Component::Life>(e).hp; }
  uint16_t count() {
    const auto* s = registry.try_get<Component::Summons>(me);
    return s ? s->count : 0;
  }
  uint16_t id(Entity e) { return registry.get<Component::BasicInfo>(e).id; }
  void blows(Entity on) { Combat::update(*es, on, 0); }
};
}  // namespace

TEST(SummonLife, ItsLifeTimeTakesItsValueASecond) {
  Pet p;
  const auto full = p.hp(p.pet);
  ASSERT_EQ(need, p.count());
  Summon::life_time(p.registry);
  EXPECT_EQ(full - drain, p.hp(p.pet));
  EXPECT_EQ(100, p.hp(p.me));  // not its owner's
}

TEST(SummonLife, AtItsEndItDiesByItsOwnHandAndItsShareIsFree) {
  Pet p;
  p.hp(p.pet) = drain;
  Summon::life_time(p.registry);
  p.blows(p.pet);
  EXPECT_EQ(0, p.hp(p.pet));
  EXPECT_EQ(0, p.count());
}

TEST(SummonLife, CommitSuicideEndsIt) {
  Pet p(AiKit::script(AiKit::pattern("Stop", R"([{"Type": "CheckOwner"}])", R"([{"Type": "CommitSuicide"}])")));
  const auto stop = [&] {
    Systems::Ai::react(p.registry, p.pet, Event::Stop, entt::null, 0, AiKit::t0, AiKit::fixed(1));
    p.blows(p.pet);
  };
  stop();
  EXPECT_GT(p.hp(p.pet), 0);  // its owner is there
  p.hp(p.me) = 0;
  Battle::player_killed(p.registry, p.me, entt::null);
  EXPECT_EQ(0, p.count());  // its owner's death clears the count
  stop();
  EXPECT_EQ(0, p.hp(p.pet));
}

TEST(SummonLife, ItsDeathGivesNoExperience) {
  Pet p;
  const auto other = TestKit::character(*p.es, owner_id + 1, 520100, 520000);
  const auto xp = p.registry.get<Component::Level>(other).xp;
  p.registry.get_or_emplace<Component::Combat>(p.pet).addDamage(p.id(other), 0, p.hp(p.pet));
  p.blows(p.pet);
  ASSERT_EQ(0, p.hp(p.pet));
  EXPECT_EQ(xp, p.registry.get<Component::Level>(other).xp);
  EXPECT_EQ(0, p.count());
}

TEST(SummonLife, ItsDamageCountsHalfForItsOwner) {
  Pet p;
  const auto wild = p.es->spawn_mob(prey, 1, 520300, 520000);
  p.registry.get_or_emplace<Component::Combat>(wild).addDamage(p.id(p.pet), 0, 100);
  p.blows(wild);
  const auto& log = p.registry.get<Component::Combat>(wild).damage_log_;
  ASSERT_EQ(1u, log.size());
  EXPECT_EQ(p.id(p.me), log[0].attacker_);
  EXPECT_EQ(50, log[0].value_);
}

TEST(SummonLife, GiveItemToOwnerHandsItOver) {
  Pet p(AiKit::script(AiKit::pattern("Stop", "[]",
                                     R"([{"Type": "GiveItemToOwner", "Item": 10030, "Count": 3}])")));
  Systems::Ai::react(p.registry, p.pet, Event::Stop, entt::null, 0, AiKit::t0, AiKit::fixed(1));
  Summon::hand_gifts(*p.es);
  size_t found = 0;
  for (const auto item : p.registry.get<Component::Inventory>(p.me).items) {
    if (item == entt::null || !p.registry.all_of<RoseCommon::ItemDef>(item)) continue;
    const auto& def = p.registry.get<RoseCommon::ItemDef>(item);
    found += def.type == static_cast<RoseCommon::ItemType>(gift_type) && def.id == gift_id;
  }
  EXPECT_EQ(1u, found);
}
