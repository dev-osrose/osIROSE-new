#pragma once

#include "packet_type.h"

// Whether a client may send a packet of `type`: never the servers' own (ISC),
// which the map server would otherwise dispatch as if a server sent them.
inline bool client_may_send(RoseCommon::ePacketType type) { return type >= RoseCommon::ePacketType::PAKSTART; }
