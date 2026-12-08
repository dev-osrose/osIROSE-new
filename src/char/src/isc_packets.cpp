#include "isc_packets.h"

#include "isc_client_status.h"
#include "packetfactory.h"

void Char::register_isc_packets() {
  using RoseCommon::Packet::IscClientStatus;
  // Both factories: char reads a transfer's blob with the one its
  // serverPacket flag names.
  RoseCommon::RecvPacketFactory::registerPacket<const uint8_t*>(
      IscClientStatus::PACKET_ID, std::function{&RoseCommon::createPacket_const<IscClientStatus>});
  RoseCommon::SendvPacketFactory::registerPacket<uint8_t*>(IscClientStatus::PACKET_ID,
                                                          std::function{&RoseCommon::createPacket<IscClientStatus>});
}
