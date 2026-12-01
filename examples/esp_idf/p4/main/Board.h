#pragma once

#include "SharedBus.h"

namespace p4 {

/// Board-supplied wiring for the devices serviced by the sole owner task.
struct Board {
  int port, sda, scl, muxAddress;
  tmp11x_shared::Endpoint first, second;
};

extern const Board board;

}  // namespace p4
