#include "gtest/gtest.h"

#include "isc_client_status.h"
#include "isc_packets.h"
#include "packetfactory.h"

#include <vector>

// A map server's IscClientStatus, as char takes it out of an ISC_TRANSFER blob.
TEST(IscPackets, CharReadsAClientStatusFromATransfer) {
  RoseCommon::register_recv_packets();
  RoseCommon::register_send_packets();
  Char::register_isc_packets();

  const auto status = RoseCommon::Packet::IscClientStatus::create(7, RoseCommon::Packet::IscClientStatus::CONNECTED);
  std::vector<uint8_t> blob;
  status.write_to_vector(blob);

  for (const auto& packet : {RoseCommon::fetchPacket<true>(blob.data()), RoseCommon::fetchPacket<false>(blob.data())}) {
    ASSERT_NE(nullptr, packet);
    const auto* read = dynamic_cast<const RoseCommon::Packet::IscClientStatus*>(packet.get());
    ASSERT_NE(nullptr, read);
    EXPECT_EQ(7, read->get_entityMapId());
  }
}
