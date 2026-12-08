#pragma once

#include "limits/admission.h"
#include "limits/bucket.h"
#include "limits/players.h"

#include <functional>

// What the node's listeners share: the connections and the players counted
// against nodeServer's limits, and the clock (a test's own).
struct NodeGate {
  Node::Admission admission;
  Node::Players players;
  std::function<Node::Clock::time_point()> now = Node::Clock::now;
};
