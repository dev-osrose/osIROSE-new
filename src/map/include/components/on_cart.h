#pragma once

#include "dataconsts.h"

namespace Component {
// On its cart (move mode DRIVE): how it went on foot before, walking or
// running, to go on so when it gets off.
struct OnCart {
  RoseCommon::MoveMode on_foot = RoseCommon::MoveMode::RUN;
};
}  // namespace Component
