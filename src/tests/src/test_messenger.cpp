#include "gtest/gtest.h"

#include "messenger.h"
#include "srv_messenger.h"
#include "srv_messenger_chat.h"

// The messenger on the character server (CThreadMSGR): lists loaded at
// login and shown, friends told who comes and goes, asking and answering,
// taking a friend off, chat between friends.

using namespace RoseCommon::Packet;
using Messenger::CharId;
using Messenger::Effect;
using Action = SrvMessenger::MessengerAction;

namespace {
constexpr CharId ann = 1, bob = 2, cid = 3;

class MessengerTest : public ::testing::Test {
 protected:
  void on(CharId who, const char* name, std::vector<Messenger::Friend> friends = {}) {
    core.online(who, name, out);
    core.loaded(who, std::move(friends), out);
  }
  template <class Packet>
  std::vector<const Packet*> sent(CharId to) const {
    std::vector<const Packet*> found;
    for (const auto& s : out.sends) {
      if (const auto* p = dynamic_cast<const Packet*>(s.packet.get()); p && s.to == to) found.push_back(p);
    }
    return found;
  }
  const SrvMessenger* last(CharId to, Action action) const {
    const SrvMessenger* found = nullptr;
    for (const auto* p : sent<SrvMessenger>(to)) {
      if (p->get_action() == action) found = p;
    }
    return found;
  }

  Messenger::Core core;
  Messenger::Out out;
};
}  // namespace

TEST_F(MessengerTest, ALoginLoadsTheListThenShowsItAndTellsTheFriends) {
  on(bob, "Bob", {{ann, "Ann", true}});
  out = {};
  core.online(ann, "Ann", out);
  EXPECT_EQ((std::vector<Effect>{{Effect::Kind::Load, ann, 0}}), out.effects);
  EXPECT_TRUE(out.sends.empty());

  core.loaded(ann, {{bob, "Bob", true}, {cid, "Cid", true}}, out);
  const auto* list = last(ann, Action::LIST);
  ASSERT_NE(nullptr, list);
  ASSERT_EQ(2u, list->get_friends().size());
  EXPECT_EQ(bob, list->get_friends(0).get_tag());
  EXPECT_EQ(SrvMessenger::ONLINE, list->get_friends(0).get_status());
  EXPECT_EQ("Bob", list->get_friends(0).get_name());
  EXPECT_EQ(SrvMessenger::OFFLINE, list->get_friends(1).get_status());

  const auto* came = last(bob, Action::CHANGE_STATUS);
  ASSERT_NE(nullptr, came);
  EXPECT_EQ(ann, came->get_tag());
  EXPECT_EQ(SrvMessenger::ONLINE, came->get_status());

  out = {};
  core.offline(ann, out);
  ASSERT_NE(nullptr, last(bob, Action::CHANGE_STATUS));
  EXPECT_EQ(SrvMessenger::OFFLINE, last(bob, Action::CHANGE_STATUS)->get_status());
}

TEST_F(MessengerTest, AFriendThatTookMeOffShowsSo) {
  on(ann, "Ann", {{bob, "Bob", false}});
  EXPECT_EQ(SrvMessenger::DELETED, last(ann, Action::LIST)->get_friends(0).get_status());
}

TEST_F(MessengerTest, AnAcceptedRequestMakesBothFriends) {
  on(ann, "Ann");
  on(bob, "Bob");
  out = {};
  core.ask(ann, "bob", out);  // any case
  const auto* asked = last(bob, Action::ADD_REQUEST);
  ASSERT_NE(nullptr, asked);
  EXPECT_EQ("Ann", asked->get_name());

  out = {};
  core.answer(bob, "Ann", true, out);
  EXPECT_EQ((std::vector<Effect>{{Effect::Kind::AddPair, ann, bob}}), out.effects);
  ASSERT_NE(nullptr, last(ann, Action::ADD_ACCEPT));
  EXPECT_EQ(bob, last(ann, Action::ADD_ACCEPT)->get_tag());
  EXPECT_EQ("Bob", last(ann, Action::ADD_ACCEPT)->get_name());
  EXPECT_EQ(ann, last(bob, Action::ADD_ACCEPT)->get_tag());

  out = {};
  core.answer(bob, "Ann", true, out);  // answered already
  EXPECT_TRUE(out.effects.empty());
}

TEST_F(MessengerTest, ARefusalAndANameNotOnline) {
  on(ann, "Ann");
  on(bob, "Bob");
  out = {};
  core.ask(ann, "Nobody", out);
  ASSERT_NE(nullptr, last(ann, Action::NOT_FOUND));
  EXPECT_EQ("Nobody", last(ann, Action::NOT_FOUND)->get_name());

  core.ask(ann, "Bob", out);
  out = {};
  core.answer(bob, "Ann", false, out);
  ASSERT_NE(nullptr, last(ann, Action::ADD_REJECT));
  EXPECT_EQ("Bob", last(ann, Action::ADD_REJECT)->get_name());
  EXPECT_TRUE(out.effects.empty());
}

TEST_F(MessengerTest, AnAnswerWithoutARequestDoesNothing) {
  on(ann, "Ann");
  on(bob, "Bob");
  out = {};
  core.answer(bob, "Ann", true, out);
  EXPECT_TRUE(out.effects.empty());
  EXPECT_TRUE(out.sends.empty());
}

TEST_F(MessengerTest, AFullListTakesNoMore) {
  std::vector<Messenger::Friend> full;
  for (CharId id = 100; id < 100 + Messenger::max_friends; ++id) full.push_back({id, "F" + std::to_string(id), true});
  on(ann, "Ann", full);
  on(bob, "Bob");
  core.ask(bob, "Ann", out);
  out = {};
  core.answer(ann, "Bob", true, out);
  EXPECT_TRUE(out.effects.empty());
}

TEST_F(MessengerTest, AFriendTakenOffIsShownDeleted) {
  on(ann, "Ann", {{bob, "Bob", true}});
  on(bob, "Bob", {{ann, "Ann", true}});
  out = {};
  core.remove(ann, bob, out);
  EXPECT_EQ((std::vector<Effect>{{Effect::Kind::Remove, ann, bob}}), out.effects);
  ASSERT_NE(nullptr, last(bob, Action::CHANGE_STATUS));
  EXPECT_EQ(SrvMessenger::DELETED, last(bob, Action::CHANGE_STATUS)->get_status());

  out = {};
  core.chat(bob, ann, "still there?", out);  // no longer listed both ways
  EXPECT_TRUE(sent<SrvMessengerChat>(ann).empty());
}

TEST_F(MessengerTest, ChatGoesToAFriendOnline) {
  on(ann, "Ann", {{bob, "Bob", true}});
  on(bob, "Bob", {{ann, "Ann", true}});
  out = {};
  core.chat(ann, bob, std::string(200, 'x'), out);
  ASSERT_EQ(1u, sent<SrvMessengerChat>(bob).size());
  EXPECT_EQ(ann, sent<SrvMessengerChat>(bob)[0]->get_tag());
  EXPECT_EQ(129u, sent<SrvMessengerChat>(bob)[0]->get_message().size());  // a chat line
  out = {};
  core.chat(ann, cid, "hi", out);  // not a friend, not on
  EXPECT_TRUE(out.sends.empty());
}
