#include "gtest/gtest.h"

#include "combat/weight.h"
#include "components/position.h"
#include "items/consumables.h"
#include "kit/ai_kit.h"
#include "kit/item_kit.h"
#include "kit/skill_kit.h"
#include "skills/casting.h"
#include "srv_skill_cast_self.h"
#include "srv_skill_cast_target.h"

// Scrolls that cast a skill (USE_ITEM_SKILL_DOING, sub type 313): cast as
// if learned, from no slot, a target skill on the object the client names;
// a refused one stays. A return scroll (type 18) takes its reader to a map
// of the same planet for 5 % of the weight carried in MP.

using namespace RoseCommon::Packet;
using RoseCommon::ItemType;
using namespace std::chrono_literals;

namespace {
constexpr size_t slot = 42;  // the first consumables slot
constexpr uint16_t scroll_kind = 313;
constexpr uint16_t heal = 1100, costly = 1101, bolt = 1102, home = 1103, dance = 1104;
constexpr uint16_t monster_id = 900;
constexpr uint16_t map = 1, planet = 1;
constexpr int32_t home_x = 5300, home_y = 5100;  // metres

std::shared_ptr<GameData> data() {
  auto d = SkillKit::data();
  auto h = SkillKit::row(GameData::Skill::self_instant);
  h.changes[0] = {Battle::At::HP, 50, 0};
  d->skills[heal] = h;
  auto c = h;
  c.costs[0] = {Battle::At::MP, 100000};
  d->skills[costly] = c;
  auto b = SkillKit::row(6);  // a magic bolt
  b.target_filter = 5;
  b.range = 1000;
  b.power = 1;
  b.damage_type = 2;
  d->skills[bolt] = b;
  auto r = SkillKit::row(18);  // a return scroll
  r.range = planet;
  r.changes[0] = {map, home_x, home_y};
  d->skills[home] = r;
  d->skills[dance] = SkillKit::row(16);  // an emotion
  d->planets = {{map, planet}};
  return d;
}

struct Reader : SkillKit::Caster {
  Reader() : Caster(data()) {
    auto& life = registry.get<Component::Life>(me);
    life.maxHp = 1000;
    life.hp = 100;
  }
  const Casting::Clock::time_point start = Casting::Clock::now();
  Entity scroll(uint16_t skill) {
    auto def = ItemKit::def(ItemType::ITEM_CONSUMABLE, scroll_kind, 500 + skill % 100);
    def.add_stat_value = skill;
    def.weight = 200;  // 10 MP to return
    return ItemKit::put(registry, me, slot, def);
  }
  bool read(std::optional<uint16_t> target = {}) { return Items::use_item(*es, me, slot, start, target); }
  bool kept() { return ItemKit::at(registry, me, slot) != entt::null; }
};
}  // namespace

TEST(Scrolls, ASelfScrollCastsItsSkillAndGoes) {
  Reader r;
  r.scroll(heal);
  ASSERT_TRUE(r.read());
  Casting::update(*r.es, r.start);
  EXPECT_EQ(1u, r.sent<SrvSkillCastSelf>().size());
  EXPECT_GT(r.hp(), 100);  // healed
  EXPECT_FALSE(r.kept());
}

TEST(Scrolls, ARefusedScrollStays) {
  Reader r;
  r.scroll(costly);
  EXPECT_FALSE(r.read());
  EXPECT_TRUE(r.kept());
  EXPECT_TRUE(r.sent<SrvSkillCastSelf>().empty());
}

TEST(Scrolls, ATargetScrollOnTheObjectNamed) {
  Reader r;
  AiKit::monster(r.registry, monster_id, 520300, 520000, 10, 1000);
  r.scroll(bolt);
  EXPECT_FALSE(r.read());  // no target
  EXPECT_TRUE(r.kept());
  ASSERT_TRUE(r.read(monster_id));
  EXPECT_EQ(1u, r.sent<SrvSkillCastTarget>().size());
  EXPECT_FALSE(r.kept());
}

TEST(Scrolls, AScrollCountsAsASkillForTheDelay) {
  Reader r;
  r.scroll(heal);
  ASSERT_TRUE(r.read());
  r.scroll(heal);
  EXPECT_FALSE(r.read());  // within 500 ms of the last skill
  EXPECT_TRUE(r.kept());
}

TEST(Scrolls, AReturnScrollTakesItsReaderToItsSpotForMp) {
  Reader r;
  r.scroll(home);
  const auto need = static_cast<int32_t>(static_cast<float>(Battle::weight(r.registry, r.me)) * 0.05f);
  ASSERT_EQ(10, need);
  const auto mp = r.mp();
  ASSERT_TRUE(r.read());
  const auto& pos = r.registry.get<Component::Position>(r.me);
  EXPECT_FLOAT_EQ(home_x * 1000.f, pos.x);
  EXPECT_FLOAT_EQ(home_y * 1000.f, pos.y);
  EXPECT_EQ(mp - need, r.mp());
  EXPECT_FALSE(r.kept());
}

TEST(Scrolls, AReturnScrollOnlyFromItsPlanetAndWithTheMp) {
  {
    Reader r;
    r.registry.get<Component::Position>(r.me).map = 2;  // another planet's
    r.scroll(home);
    EXPECT_FALSE(r.read());
    EXPECT_TRUE(r.kept());
  }
  {
    Reader r;
    r.scroll(home);
    r.mp() = 9;
    EXPECT_FALSE(r.read());
    EXPECT_TRUE(r.kept());
  }
}

TEST(Scrolls, AnEmotionIsJustUsed) {
  Reader r;
  r.scroll(dance);
  EXPECT_TRUE(r.read());
  EXPECT_FALSE(r.kept());
}
