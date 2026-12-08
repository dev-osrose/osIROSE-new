#pragma once

namespace Char {

// The packets the map servers send to char inside ISC_TRANSFER that the
// packets library's factories lack (IscClientStatus): without them char
// dropped each one as "Empty/not parsable packet".
void register_isc_packets();

}  // namespace Char
