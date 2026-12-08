#include "gtest/gtest.h"

#include "cli_revive_set_pos.h"
#include "cli_set_weight_req.h"
#include "packetfactory.h"

// The client packets the map server has handlers for must come out of the
// receive factory as their own class; one it lacks is "not handled"
// (osIROSE-new#222: PAKCS_REVIVE_SET_POS, 0x536 / the original's 0x0756).
namespace {
template <typename Packet>
bool comes_out_as_itself(const Packet& sent) {
  RoseCommon::register_recv_packets();
  const auto buffer = sent.getPacked();
  const auto packet = RoseCommon::fetchPacket<false>(buffer.get());
  return packet && packet->get_type() == Packet::PACKET_ID && dynamic_cast<const Packet*>(packet.get());
}
}  // namespace

TEST(RecvFactory, ARevivePointRequestComesOutAsCliReviveSetPos) {
  EXPECT_TRUE(comes_out_as_itself(RoseCommon::Packet::CliReviveSetPos::create()));
}

TEST(RecvFactory, AWeightRequestComesOutAsCliSetWeightReq) {
  EXPECT_TRUE(comes_out_as_itself(RoseCommon::Packet::CliSetWeightReq::create(uint8_t{50})));
}
