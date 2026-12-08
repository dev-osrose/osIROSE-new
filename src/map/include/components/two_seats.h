#pragma once

#include "entity.h"

// Two seats on a cart: a driver with a seat takes a guest along.
namespace Component {
struct Passenger {  // in `driver`'s cart
  Entity driver;
};
struct Carrying {  // has `guest` in its cart
  Entity guest;
};
struct Invited {  // asked along by `by`
  Entity by;
};
}  // namespace Component
