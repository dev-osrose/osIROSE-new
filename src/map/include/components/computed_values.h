#pragma once

#include "dataconsts.h"

namespace Component {
  struct ComputedValues {
    RoseCommon::Command command = RoseCommon::Command::STOP;
    RoseCommon::MoveMode moveMode = RoseCommon::MoveMode::RUN;
    uint16_t runSpeed = RoseCommon::BASE_MOVE_SPEED;
    uint16_t atkSpeed = 30;
    uint8_t weightRate = 0;
    uint32_t subFlag = 0;
    
    float attackRange = 220.f;  // cm: bare hands' reach and a body's width
    int32_t critChance = 1;
    
    uint32_t regenDt = 0; // Used for hp/mp regen
  };
}
