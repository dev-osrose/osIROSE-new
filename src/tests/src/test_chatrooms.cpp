#include "gtest/gtest.h"

#include "chat_line.h"
#include "chatrooms.h"
#include "cli_chatroom.h"
#include "cli_chatroom_message.h"
#include "packetfactory.h"
#include "srv_chatroom.h"
#include "srv_chatroom_message.h"

// Chat rooms on the character server (CChatROOM).

using namespace Chatrooms;
using RoseCommon::Packet::SrvChatroom;
using RoseCommon::Packet::SrvChatroomMessage;
using Result = SrvChatroom::ChatroomResult;

namespace {
class ChatroomsTest : public ::testing::Test {
 protected:
  // Ann (1) made room 1, Bea (2) joined.
  void ann_and_bea() {
    core.make(1, "Ann", most_members, "Hi", std::nullopt, out);
    core.join(2, "Bea", 1, std::nullopt, out);
    out = {};
  }
  template <class Packet = SrvChatroom>
  std::vector<const Packet*> told(CharId to) const {
    std::vector<const Packet*> found;
    for (const auto& s : out) {
      if (const auto* p = dynamic_cast<const Packet*>(s.packet.get()); p && s.to == to) found.push_back(p);
    }
    return found;
  }
  std::optional<Result> result(CharId to) const {
    const auto t = told(to);
    return t.size() == 1 ? std::optional{t[0]->get_result()} : std::nullopt;
  }
  const Out& join(CharId who, const char* name, RoomId room, std::optional<std::string> password = std::nullopt) {
    out = {};
    core.join(who, name, room, password, out);
    return out;
  }

  Chatrooms::Core core;
  Out out;
};
}  // namespace

TEST_F(ChatroomsTest, ARoomIsMadeAndJoined) {
  core.make(1, "Ann", most_members, "Hi", std::nullopt, out);
  ASSERT_EQ(Result::MADE, result(1));
  EXPECT_EQ(1, told(1)[0]->get_id());
  EXPECT_EQ("Hi", told(1)[0]->get_title());
  join(2, "Bea", 1);
  ASSERT_EQ(Result::USER_ADDED, result(1));
  EXPECT_EQ(2, told(1)[0]->get_member().get_id());
  EXPECT_EQ("Bea", told(1)[0]->get_member().get_name());
  ASSERT_EQ(Result::JOINED, result(2));
  EXPECT_EQ(2, told(2)[0]->get_id());
  ASSERT_EQ(1u, told(2)[0]->get_members().size());
  EXPECT_EQ("Ann", told(2)[0]->get_members()[0].get_name());
  EXPECT_EQ(1u, out[0].to);  // the room is told before the joiner
}

TEST_F(ChatroomsTest, AMessageGoesToEveryMemberTheSenderToo) {
  ann_and_bea();
  core.say(2, "hey", out);
  for (const CharId who : {1u, 2u}) {
    ASSERT_EQ(1u, told<SrvChatroomMessage>(who).size());
    EXPECT_EQ(2, told<SrvChatroomMessage>(who)[0]->get_target());
    EXPECT_EQ("hey", told<SrvChatroomMessage>(who)[0]->get_message());
  }
  out = {};
  core.say(9, "x", out);  // out of a room: nowhere
  EXPECT_TRUE(out.empty());
  core.say(1, std::string(400, 'a'), out);  // too long: cut
  EXPECT_EQ(Chat::max_line, told<SrvChatroomMessage>(1)[0]->get_message().size());
}

TEST_F(ChatroomsTest, RefusalsFullPasswordAndMissingRoom) {
  core.make(1, "Ann", most_members, "Locked", "pw", out);
  join(2, "Bea", 1);
  EXPECT_EQ(Result::INVALID_PASSWORD, result(2));
  join(2, "Bea", 1, "no");
  EXPECT_EQ(Result::INVALID_PASSWORD, result(2));
  join(2, "Bea", 1, "pw");
  EXPECT_EQ(Result::JOINED, result(2));
  join(3, "Cid", 42);
  EXPECT_EQ(Result::NOT_FOUND, result(3));

  Chatrooms::Core duo;  // two at most here
  duo.make(1, "Ann", 2, "Duo", std::nullopt, out);
  duo.join(2, "Bea", 1, std::nullopt, out);
  out = {};
  duo.join(3, "Cid", 1, std::nullopt, out);
  EXPECT_EQ(Result::FULL, result(3));
  out = {};
  duo.make(4, "Dot", most_members, "  ", std::nullopt, out);  // no title
  EXPECT_EQ(Result::MAKE_FAILED, result(4));
}

TEST_F(ChatroomsTest, LeavingTellsTheOthersAndTheLastOutEndsTheRoom) {
  ann_and_bea();
  core.leave(1, out);
  ASSERT_EQ(Result::USER_LEFT, result(2));
  EXPECT_EQ(1, told(2)[0]->get_user_id());
  EXPECT_TRUE(told(1).empty());
  join(3, "Cid", 1);
  out = {};
  core.kick(2, 3, out);  // Bea owns it now
  EXPECT_EQ(Result::KICKED, result(3));
  core.leave(2, out);
  join(4, "Dot", 1);
  EXPECT_EQ(Result::NOT_FOUND, result(4));
}

TEST_F(ChatroomsTest, AKickIsTheOwnersAndTheKickedIsOut) {
  ann_and_bea();
  core.kick(2, 1, out);  // not the owner
  EXPECT_TRUE(out.empty());
  core.kick(1, 2, out);
  ASSERT_EQ(Result::KICKED, result(2));
  EXPECT_EQ(2, told(2)[0]->get_user_id());
  EXPECT_EQ(Result::USER_LEFT, result(1));
  out = {};
  core.say(2, "x", out);
  EXPECT_TRUE(out.empty());
}

TEST_F(ChatroomsTest, MakingOrJoiningWhileInARoomLeavesItFirst) {
  ann_and_bea();
  core.make(2, "Bea", most_members, "Mine", std::nullopt, out);
  EXPECT_EQ(Result::USER_LEFT, result(1));
  ASSERT_EQ(Result::MADE, result(2));
  EXPECT_EQ(2, told(2)[0]->get_id());  // the next free room
  out = {};
  core.say(1, "x", out);
  EXPECT_TRUE(told<SrvChatroomMessage>(2).empty());
}

TEST_F(ChatroomsTest, GoingOfflineLeavesTheRoom) {
  ann_and_bea();
  core.offline(2, out);
  EXPECT_EQ(Result::USER_LEFT, result(1));
  out = {};
  core.offline(9, out);
  EXPECT_TRUE(out.empty());
}

TEST_F(ChatroomsTest, TheListPagesByFifteenFromAnIdOfAType) {
  for (CharId who = 1; who <= 17; ++who) {
    const auto password = who == 3 ? std::optional<std::string>{"pw"} : std::nullopt;
    core.make(who, "X", most_members, "Room " + std::to_string(who), password, out);
  }
  out = {};
  core.list(50, 0, 1, out);
  ASSERT_EQ(Result::LIST, result(50));  // more past it
  const auto rooms = told(50)[0]->get_rooms();
  ASSERT_EQ(page, rooms.size());
  EXPECT_EQ(1, rooms[0].get_id());
  EXPECT_EQ(1, rooms[0].get_users());
  EXPECT_EQ("Room 1", rooms[0].get_title());
  EXPECT_EQ(1, rooms[2].get_room_type());  // a password makes the type 1
  out = {};
  core.list(50, 0, 16, out);
  ASSERT_EQ(Result::LIST_END, result(50));
  EXPECT_EQ(2u, told(50)[0]->get_rooms().size());
  out = {};
  core.list(50, 1, 1, out);
  ASSERT_EQ(Result::LIST_END, result(50));
  EXPECT_EQ(1u, told(50)[0]->get_rooms().size());
}

TEST_F(ChatroomsTest, LongTitlesAndPasswordsAreCut) {
  core.make(1, "Ann", most_members, std::string(80, 't'), std::string(40, 'p'), out);
  out = {};
  core.list(2, 0, 1, out);
  EXPECT_EQ(title_max, told(2)[0]->get_rooms()[0].get_title().size());
  join(2, "Bea", 1, std::string(password_max, 'p'));
  EXPECT_EQ(Result::JOINED, result(2));
}

TEST_F(ChatroomsTest, MemberIdsStayUniqueHoweverManyComeAndGo) {
  core.make(1, "Ann", most_members, "Hi", std::nullopt, out);
  for (int i = 0; i < UINT16_MAX - 1; ++i) {  // enough for the counter to come round
    core.join(2, "Bea", 1, std::nullopt, out);
    core.leave(2, out);
    out.clear();
  }
  std::vector<uint16_t> ids{1};
  for (CharId who = 2; who <= 8; ++who) {
    join(who, "X", 1);
    ASSERT_EQ(Result::JOINED, result(who));
    const auto me = told(who)[0]->get_id();
    EXPECT_EQ(ids.end(), std::ranges::find(ids, me)) << me;
    ids.push_back(me);
  }
}

TEST(ChatroomPackets, TheCharacterServerReadsThem) {
  using namespace RoseCommon::Packet;
  RoseCommon::register_recv_packets();
  std::vector<uint8_t> buffer;
  auto make = CliChatroom::create(CliChatroom::MAKE);
  make.set_room_type(0).set_max_users(8).set_title("Hi").set_password({"pw"});
  make.write_to_vector(buffer);
  const auto read = RoseCommon::fetchPacket(buffer.data());
  ASSERT_NE(nullptr, read);
  const auto& got = dynamic_cast<const CliChatroom&>(*read);
  EXPECT_EQ("Hi", got.get_title());
  EXPECT_EQ(std::vector<std::string>{"pw"}, got.get_password());
  buffer.clear();
  CliChatroomMessage::create("hey").write_to_vector(buffer);
  EXPECT_NE(nullptr, RoseCommon::fetchPacket(buffer.data()));
}
