#include "gtest/gtest.h"

#include "chat/normal_chat.h"
#include "chat/shout_chat.h"
#include "chat/whisper_chat.h"
#include "client_packets.h"
#include "components/life.h"
#include "components/muted.h"
#include "components/position.h"
#include "isc_gm.h"
#include "kit/gm_kit.h"
#include "srv_normal_chat.h"
#include "srv_shout_chat.h"

#include <chrono>

// /kick, /mute, /unmute, /goto and /summon, on this map and across maps
// (ISC_GM through the char server, as transfer_char delivers it).

using GmKit::say;
using RoseCommon::Packet::IscGm;

namespace {
// What the char server would carry: the ISC_GMs `from` sent to a character.
std::vector<std::pair<std::string, const IscGm*>> carried(EntitySystem& from) {
  std::vector<std::pair<std::string, const IscGm*>> found;
  for (const auto& m : from.registry().ctx<Outbox>().messages) {
    if (m.to != Outbox::To::Character) continue;
    if (const auto* p = dynamic_cast<const IscGm*>(m.packet.get())) found.emplace_back(m.character, p);
  }
  return found;
}

// Delivers the one ISC_GM `from` sent to the character named in it on `to`,
// as transfer_char does.
void deliver(EntitySystem& from, EntitySystem& to) {
  const auto sent = carried(from);
  ASSERT_EQ(1u, sent.size());
  const auto entity = to.get_entity_from_name(sent[0].first);
  ASSERT_TRUE(entity != entt::null);
  // Read again from bytes, as the other map gets it.
  std::vector<uint8_t> bytes;
  sent[0].second->write_to_vector(bytes);
  const auto packet = IscGm::create(bytes.data());
  to.registry().ctx<Outbox>().messages.clear();
  Gm::isc(to, entity, packet);
}

// The last whisper `entity` got since the outbox was last emptied.
std::string whispered(EntitySystem& es, Entity entity) {
  std::string text;
  for (const auto& [m, w] : GmKit::sent<RoseCommon::Packet::SrvWhisperChat>(es)) {
    if (m.to == Outbox::To::Entity && m.entity == entity) text = w->get_message();
  }
  return text;
}

// A second map's entity system, with its players on map 2.
Entity on_map_2(EntitySystem& es, uint16_t id, uint16_t level, float x, float y) {
  const auto entity = GmKit::character(es, id, level, x, y);
  es.registry().get<Component::Position>(entity).map = 2;
  return entity;
}

size_t chat_lines(EntitySystem& es) {
  return GmKit::sent<RoseCommon::Packet::SrvNormalChat>(es).size() +
         GmKit::sent<RoseCommon::Packet::SrvShoutChat>(es).size() +
         GmKit::sent<RoseCommon::Packet::SrvWhisperChat>(es).size();
}

bool closing(EntitySystem& es, Entity entity) {
  const auto& c = es.registry().ctx<Outbox>().closing;
  return std::find(c.begin(), c.end(), entity) != c.end();
}
}  // namespace

TEST(GmAcross, NeedTheGmLevel) {
  auto es = TestKit::entity_system();
  const auto me = GmKit::character(*es, 1, GmKit::player);
  GmKit::character(*es, 2, GmKit::player);
  for (const auto* line : {"/kick Player2", "/mute Player2 5", "/unmute Player2", "/goto Player2", "/summon Player2"}) {
    EXPECT_EQ("", say(*es, me, line)) << line;
  }
  const auto gm = GmKit::character(*es, 3, GmKit::gm);
  const auto help = say(*es, gm, "/help");
  for (const auto* name : {"/kick", "/mute", "/unmute", "/goto", "/summon"}) {
    EXPECT_NE(std::string::npos, help.find(std::string("- ") + name + ": ")) << name;
  }
}

TEST(GmAcross, KickClosesAPlayerOnThisMap) {
  auto es = TestKit::entity_system();
  const auto me = GmKit::character(*es, 1, GmKit::gm);
  const auto other = GmKit::character(*es, 2, GmKit::player);
  EXPECT_EQ("Kicked Player2", say(*es, me, "/kick Player2"));
  EXPECT_TRUE(closing(*es, other));
  EXPECT_EQ("You cannot kick yourself", say(*es, me, "/kick Player1"));
  EXPECT_FALSE(closing(*es, me));
  EXPECT_EQ(GmKit::wrong("Missing arguments: got 0, needs at least 1", "/kick"), say(*es, me, "/kick"));
}

TEST(GmAcross, NothingForOneAboveTheGm) {
  auto es = TestKit::entity_system();
  const auto me = GmKit::character(*es, 1, GmKit::gm, 1000, 1000);
  const auto admin = GmKit::character(*es, 2, GmKit::admin, 5000, 5000);
  for (const auto* line : {"/kick Player2", "/mute Player2 5", "/unmute Player2", "/summon Player2"}) {
    EXPECT_EQ("Player2 is above your level", say(*es, me, line)) << line;
  }
  EXPECT_FALSE(closing(*es, admin));
  EXPECT_FALSE(es->registry().all_of<Component::Muted>(admin));
  EXPECT_EQ(5000.f, es->registry().get<Component::Position>(admin).x);
  // /goto takes no level: a GM may go where an admin is.
  EXPECT_EQ("Went to Player2 on map 1", say(*es, me, "/goto Player2"));
  EXPECT_EQ(5000.f, es->registry().get<Component::Position>(me).x);
}

TEST(GmAcross, MuteStopsChatUntilUnmuted) {
  auto es = TestKit::entity_system();
  auto& registry = es->registry();
  auto& outbox = registry.ctx<Outbox>();
  const auto me = GmKit::character(*es, 1, GmKit::gm);
  const auto other = GmKit::character(*es, 2, GmKit::player);
  const auto before = std::chrono::system_clock::now();
  EXPECT_EQ("Muted Player2 for 10 min", say(*es, me, "/mute Player2 10 spam in town"));
  const auto until = registry.get<Component::Muted>(other).until;
  EXPECT_GE(until, before + std::chrono::minutes(10));
  EXPECT_LE(until, std::chrono::system_clock::now() + std::chrono::minutes(10));

  outbox.messages.clear();
  Chat::normal_chat(*es, other, RoseCommon::Packet::CliNormalChat::create("hello"));
  Chat::shout_chat(*es, other, RoseCommon::Packet::CliShoutChat::create("hello"));
  Chat::whisper_chat(*es, other, RoseCommon::Packet::CliWhisperChat::create("Player1", "hello"));
  EXPECT_EQ(0u, chat_lines(*es));

  EXPECT_EQ("Unmuted Player2", say(*es, me, "/unmute Player2"));
  EXPECT_FALSE(registry.all_of<Component::Muted>(other));
  outbox.messages.clear();
  Chat::normal_chat(*es, other, RoseCommon::Packet::CliNormalChat::create("hello"));
  EXPECT_EQ(1u, chat_lines(*es));
}

TEST(GmAcross, MuteTakesOneMinuteToAWeekAndNotOneself) {
  auto es = TestKit::entity_system();
  const auto me = GmKit::character(*es, 1, GmKit::gm);
  GmKit::character(*es, 2, GmKit::player);
  EXPECT_EQ(GmKit::wrong("Missing arguments: got 1, needs at least 2", "/mute"), say(*es, me, "/mute Player2"));
  for (const auto* minutes : {"0", "10081", "soon"}) {
    EXPECT_EQ(GmKit::wrong(std::string("'") + minutes + "' is not a valid number of minutes: 1-10080 (a week)", "/mute"),
              say(*es, me, std::string("/mute Player2 ") + minutes))
        << minutes;
  }
  EXPECT_EQ("Muted Player2 for 10080 min", say(*es, me, "/mute Player2 10080"));
  EXPECT_EQ("You cannot mute or unmute yourself", say(*es, me, "/mute Player1 5"));
  EXPECT_EQ("You cannot mute or unmute yourself", say(*es, me, "/unmute Player1"));
}

TEST(GmAcross, AnEndedMuteChatsAgain) {
  auto es = TestKit::entity_system();
  const auto other = GmKit::character(*es, 2, GmKit::player);
  es->registry().emplace<Component::Muted>(other, std::chrono::system_clock::now() - std::chrono::seconds(1));
  Chat::normal_chat(*es, other, RoseCommon::Packet::CliNormalChat::create("hello"));
  EXPECT_EQ(1u, chat_lines(*es));
}

TEST(GmAcross, AMutedGmCommandsButBroadcastsNothing) {
  auto es = TestKit::entity_system();
  const auto me = GmKit::character(*es, 1, GmKit::gm);
  es->registry().emplace<Component::Muted>(me, std::chrono::system_clock::now() + std::chrono::minutes(5));
  EXPECT_EQ("You are muted", say(*es, me, "/broadcast hello"));
  EXPECT_EQ("You are muted", say(*es, me, "/whisper Player2 hello"));
  EXPECT_NE(std::string::npos, say(*es, me, "/pos").find("Map 1"));
}

TEST(GmAcross, SummonAndGotoOnThisMap) {
  auto es = TestKit::entity_system();
  auto& registry = es->registry();
  const auto me = GmKit::character(*es, 1, GmKit::gm, 1000, 2000);
  const auto other = GmKit::character(*es, 2, GmKit::player, 7000, 8000);
  EXPECT_EQ("Summoned Player2", say(*es, me, "/summon Player2"));
  EXPECT_EQ(1000.f, registry.get<Component::Position>(other).x);
  EXPECT_EQ(2000.f, registry.get<Component::Position>(other).y);

  registry.get<Component::Position>(other).x = 7000;
  EXPECT_EQ("Went to Player2 on map 1", say(*es, me, "/goto Player2"));
  EXPECT_EQ(7000.f, registry.get<Component::Position>(me).x);

  EXPECT_EQ("That is you", say(*es, me, "/goto Player1"));
  EXPECT_EQ("That is you", say(*es, me, "/summon Player1"));
  registry.get<Component::Life>(other).hp = 0;
  EXPECT_EQ("Player2 is dead", say(*es, me, "/summon Player2"));
}

TEST(GmAcross, SummonFromAnotherMap) {
  auto here = TestKit::entity_system();
  auto there = TestKit::entity_system();
  const auto me = GmKit::character(*here, 1, GmKit::gm, 1000, 2000);
  const auto other = on_map_2(*there, 2, GmKit::player, 7000, 8000);

  EXPECT_EQ("Looking for Player2 on the other maps", say(*here, me, "/summon Player2"));
  const auto asked = carried(*here);
  ASSERT_EQ(1u, asked.size());
  EXPECT_EQ("Player2", asked[0].first);
  EXPECT_EQ(IscGm::SUMMON, asked[0].second->get_action());
  EXPECT_EQ("Player1", asked[0].second->get_gm());
  EXPECT_EQ(GmKit::gm, asked[0].second->get_gmLevel());

  deliver(*here, *there);
  const auto& pos = there->registry().get<Component::Position>(other);
  EXPECT_EQ(1, pos.map);
  EXPECT_EQ(1000.f, pos.x);
  EXPECT_EQ(2000.f, pos.y);

  deliver(*there, *here);
  EXPECT_EQ("Summoned Player2", whispered(*here, me));
}

TEST(GmAcross, GotoAnotherMap) {
  auto here = TestKit::entity_system();
  auto there = TestKit::entity_system();
  const auto me = GmKit::character(*here, 1, GmKit::gm, 1000, 2000);
  on_map_2(*there, 2, GmKit::player, 7000, 8000);
  say(*here, me, "/goto Player2");
  deliver(*here, *there);
  deliver(*there, *here);
  EXPECT_EQ("Went to Player2 on map 2", whispered(*here, me));
  const auto& pos = here->registry().get<Component::Position>(me);
  EXPECT_EQ(2, pos.map);
  EXPECT_EQ(7000.f, pos.x);
  EXPECT_EQ(8000.f, pos.y);
}

TEST(GmAcross, KickAndMuteOnAnotherMap) {
  auto here = TestKit::entity_system();
  auto there = TestKit::entity_system();
  const auto me = GmKit::character(*here, 1, GmKit::gm);
  const auto other = on_map_2(*there, 2, GmKit::player, 7000, 8000);

  say(*here, me, "/mute Player2 30");
  EXPECT_EQ(30, carried(*here)[0].second->get_minutes());
  deliver(*here, *there);
  EXPECT_TRUE(there->registry().all_of<Component::Muted>(other));
  deliver(*there, *here);
  EXPECT_EQ("Muted Player2 for 30 min", whispered(*here, me));

  say(*here, me, "/unmute Player2");
  deliver(*here, *there);
  EXPECT_FALSE(there->registry().all_of<Component::Muted>(other));

  say(*here, me, "/kick Player2");
  deliver(*here, *there);
  EXPECT_TRUE(closing(*there, other));
  deliver(*there, *here);
  EXPECT_EQ("Kicked Player2", whispered(*here, me));
}

TEST(GmAcross, AnotherMapRefusesOneAboveTheGm) {
  auto here = TestKit::entity_system();
  auto there = TestKit::entity_system();
  const auto me = GmKit::character(*here, 1, GmKit::gm);
  const auto admin = on_map_2(*there, 2, GmKit::admin, 7000, 8000);
  say(*here, me, "/kick Player2");
  deliver(*here, *there);
  EXPECT_FALSE(closing(*there, admin));
  deliver(*there, *here);
  EXPECT_EQ("Player2 is above your level", whispered(*here, me));
}

TEST(GmAcross, AnAnswerNobodyAskedForDoesNothing) {
  auto es = TestKit::entity_system();
  const auto me = GmKit::character(*es, 1, GmKit::gm, 1000, 2000);
  es->registry().ctx<Outbox>().messages.clear();
  Gm::isc(*es, me, IscGm::create(IscGm::ANSWER, "Player2", 0, 0, 3, 50, 60, "Went to Player2 on map 3"));
  EXPECT_EQ("", whispered(*es, me));
  EXPECT_EQ(1, es->registry().get<Component::Position>(me).map);
}

TEST(GmAcross, NoAnswerTellsTheGmOnce) {
  auto here = TestKit::entity_system();
  auto there = TestKit::entity_system();
  const auto me = GmKit::character(*here, 1, GmKit::gm);
  say(*here, me, "/goto Nobody");
  here->registry().ctx<Outbox>().messages.clear();
  Gm::no_answer(*here, me, "Nobody");
  EXPECT_EQ("Nobody is not online, or no map answered", whispered(*here, me));
  here->registry().ctx<Outbox>().messages.clear();
  Gm::no_answer(*here, me, "Nobody");
  EXPECT_EQ("", whispered(*here, me));

  // Answered in time: nothing more.
  on_map_2(*there, 2, GmKit::player, 7000, 8000);
  say(*here, me, "/goto Player2");
  deliver(*here, *there);
  deliver(*there, *here);
  here->registry().ctx<Outbox>().messages.clear();
  Gm::no_answer(*here, me, "Player2");
  EXPECT_EQ("", whispered(*here, me));
}

// A client's own ISC packet (a forged ISC_GM above all) is never dispatched.
TEST(GmAcross, ClientsSendNoServerPackets) {
  using RoseCommon::ePacketType;
  EXPECT_FALSE(client_may_send(ePacketType::ISC_GM));
  EXPECT_FALSE(client_may_send(ePacketType::ISC_TRANSFER_CHAR));
  EXPECT_FALSE(client_may_send(ePacketType::ISC_ALIVE));
  EXPECT_TRUE(client_may_send(ePacketType::PAKCS_ALIVE));
  EXPECT_TRUE(client_may_send(ePacketType::PAKCS_NORMAL_CHAT));
}
