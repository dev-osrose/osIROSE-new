#include "gtest/gtest.h"

#include "cli_messenger.h"
#include "epackettype.h"
#include "packetfactory.h"
#include "srv_messenger.h"

#include <cstring>

// The friends list packets as the client lays them out (tag_MCMD_HEADER and
// the cli_/wsv_MCMD_* structs in Net_Prototype.h): one command byte, then
// what that command carries.

using namespace RoseCommon::Packet;

namespace {
constexpr size_t header = 6;  // size, type, crc

std::vector<uint8_t> raw(RoseCommon::ePacketType type, std::vector<uint8_t> body) {
  std::vector<uint8_t> out(header);
  body.insert(body.begin(), out.begin(), out.end());
  const auto size = static_cast<uint16_t>(body.size());
  const auto kind = static_cast<uint16_t>(type);
  std::memcpy(body.data(), &size, 2);
  std::memcpy(body.data() + 2, &kind, 2);
  return body;
}
}  // namespace

TEST(MessengerPackets, AnAnswerCarriesTheIndexThenTheName) {
  RoseCommon::register_recv_packets();
  const auto bytes = raw(RoseCommon::ePacketType::PAKCS_MESSENGER, {2, 5, 0, 'B', 'o', 'b', 0});
  const auto packet = RoseCommon::fetchPacket(bytes.data());
  const auto* answer = dynamic_cast<const CliMessenger*>(packet.get());
  ASSERT_NE(nullptr, answer);
  EXPECT_EQ(CliMessenger::ADD_ACCEPT, answer->get_action());
  EXPECT_EQ(5, answer->get_index());
  EXPECT_EQ("Bob", answer->get_name());

  const auto removal = CliMessenger::create(raw(RoseCommon::ePacketType::PAKCS_MESSENGER, {5, 9, 0, 0, 0}).data());
  EXPECT_EQ(CliMessenger::DELETE, removal.get_action());
  EXPECT_EQ(9u, removal.get_tag());
}

TEST(MessengerPackets, TheListIsACountThenTagStatusAndName) {
  SrvMessenger::MessengerFriend row;
  row.set_tag(9).set_status(SrvMessenger::OFFLINE).set_name("Ann");
  auto list = SrvMessenger::create(SrvMessenger::LIST);
  list.set_friends({row});
  std::vector<uint8_t> bytes;
  list.write_to_vector(bytes);
  EXPECT_EQ((std::vector<uint8_t>{6, 1, 9, 0, 0, 0, 8, 'A', 'n', 'n', 0}),
            std::vector<uint8_t>(bytes.begin() + header, bytes.end()));
}
