// Copyright 2016 Chirstopher Torres (Raven), L3nn0x
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
// http ://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

#ifndef _CROSECLIENT_H_
#define _CROSECLIENT_H_

#include "crosesocket.h"

namespace Core {
class INetwork;
}

namespace RoseCommon {
class CRoseServer;

class CRoseClient : public CRoseSocket {
 friend class CRoseServer;
 public:
  CRoseClient();
  CRoseClient(std::unique_ptr<Core::INetwork> _sock);
  virtual ~CRoseClient();

  // Called every 250 ms while the client is active, from the server's
  // housekeeping thread: for checks that need time to pass.
  virtual void tick() {}

  // Whether the server closes this client after 5 minutes without a packet.
  [[nodiscard]] virtual bool idle_timeout_applies() const { return true; }
};

}

#endif
