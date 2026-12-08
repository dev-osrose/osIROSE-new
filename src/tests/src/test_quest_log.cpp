#include "gtest/gtest.h"

#include "quests/quest_log.h"

using Component::Quests;

namespace {
Quests sample() {
  Quests q{};
  q.episodes[1] = -2;
  q.unions[9] = 300;
  QuestLog::set_switch(q, 40, true);
  QuestLog::set_switch(q, 511, true);
  auto& quest = q.quests[3];
  quest.id = 1001;
  quest.expires = 77;
  quest.vars[0] = 5;
  quest.vars[9] = -1;
  quest.switches = 0x80000001u;
  quest.items[1] = {13, 12, 4};
  return q;
}

bool same(const Quests& a, const Quests& b) {
  if (a.episodes != b.episodes || a.jobs != b.jobs || a.planets != b.planets || a.unions != b.unions ||
      a.switches != b.switches)
    return false;
  for (size_t slot = 0; slot < a.quests.size(); ++slot) {
    const auto& x = a.quests[slot];
    const auto& y = b.quests[slot];
    if (x.id != y.id || x.expires != y.expires || x.vars != y.vars || x.switches != y.switches) return false;
    for (size_t n = 0; n < x.items.size(); ++n) {
      if (x.items[n].type != y.items[n].type || x.items[n].id != y.items[n].id || x.items[n].count != y.items[n].count)
        return false;
    }
  }
  return true;
}
}  // namespace

TEST(QuestLog, SwitchesAreBitsThirtyTwoToAWord) {
  Quests q{};
  QuestLog::set_switch(q, 40, true);
  EXPECT_TRUE(QuestLog::switch_on(q, 40));
  EXPECT_FALSE(QuestLog::switch_on(q, 41));
  EXPECT_EQ(1u << 8, q.switches[1]);
  QuestLog::set_switch(q, 40, false);
  EXPECT_FALSE(QuestLog::switch_on(q, 40));
}

TEST(QuestLog, ASwitchPastTheLastIsOffAndCannotBeSet) {
  Quests q{};
  QuestLog::set_switch(q, 512, true);
  EXPECT_FALSE(QuestLog::switch_on(q, 512));
  EXPECT_EQ(Quests{}.switches, q.switches);
}

TEST(QuestLog, AQuestIsFoundByItsIdAndTheFirstFreeSlotIsUsed) {
  Quests q{};
  q.quests[0].id = 7;
  q.quests[2].id = 1001;
  EXPECT_EQ(2, QuestLog::slot_of(q, 1001));
  EXPECT_FALSE(QuestLog::slot_of(q, 1002).has_value());
  EXPECT_EQ(1, QuestLog::free_slot(q));
  for (auto& quest : q.quests) quest.id = 1;
  EXPECT_FALSE(QuestLog::free_slot(q).has_value());
}

TEST(QuestLog, NoQuestIsFoundForIdZero) {
  EXPECT_FALSE(QuestLog::slot_of(Quests{}, 0).has_value());
}

TEST(QuestLog, ThePacketCarriesEachQuestInItsSlotAndTheVariablesBits) {
  const auto p = QuestLog::packet(sample());
  EXPECT_EQ(0xFFFE, p.get_episodes(1));
  EXPECT_EQ(300, p.get_unions(9));
  EXPECT_EQ(1u << 8, p.get_switches(1));
  EXPECT_EQ(1u << 31, p.get_switches(15));
  const auto quest = p.get_quests(3);
  EXPECT_EQ(1001, quest.get_id());
  EXPECT_EQ(77u, quest.get_timer());
  EXPECT_EQ(5, quest.get_vars(0));
  EXPECT_EQ(0xFFFF, quest.get_vars(9));
  EXPECT_EQ(0x80000001u, quest.get_switches());
  const auto item = quest.get_items(1);
  EXPECT_EQ(13u, item.get_header().get_type());
  EXPECT_EQ(12u, item.get_header().get_id());
  EXPECT_EQ(4u, item.get_data().get_count());
  EXPECT_EQ(0u, quest.get_items(0).get_header().get_type());
  EXPECT_EQ(0, p.get_quests(0).get_id());
}

TEST(QuestLog, TheJsonReadsBackWhatItWrites) {
  EXPECT_TRUE(same(sample(), QuestLog::from_json(QuestLog::to_json(sample()))));
}

TEST(QuestLog, NothingOrSomethingUnreadableIsNoQuests) {
  EXPECT_TRUE(same(Quests{}, QuestLog::from_json("")));
  EXPECT_TRUE(same(Quests{}, QuestLog::from_json("{}")));
  EXPECT_TRUE(same(Quests{}, QuestLog::from_json("[]")));
  EXPECT_TRUE(same(Quests{}, QuestLog::from_json("not json")));
}

TEST(QuestLog, QuestsInSlotsPastTheTenAreDropped) {
  const auto q = QuestLog::from_json(R"({"quests":[{"slot":10,"id":5},{"slot":2,"id":6}]})");
  EXPECT_EQ(6, q.quests[2].id);
  EXPECT_FALSE(QuestLog::slot_of(q, 5).has_value());
}
