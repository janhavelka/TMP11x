#pragma once

#include "../common/CliConsole.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace tmp11x_arduino {

// Each call handles at most one USB packet. The caller retains unsent bytes.
inline constexpr std::size_t consoleChunk = 64;

template<class SerialPort>
std::size_t readBytes(SerialPort& port, std::uint8_t* out, std::size_t capacity) {
  std::size_t used = 0;
  if (!out || !capacity) return used;
  while (used < std::min(capacity, consoleChunk)) {
    const int available = port.available();
    if (available < 0) return SIZE_MAX;
    if (!available) break;
    const int value = port.read();
    if (value < 0) return SIZE_MAX;
    out[used++] = static_cast<std::uint8_t>(value);
  }
  const int queued = port.available();
  return queued < 0 ? SIZE_MAX : tmp11x_cli::checkedUsbRead(used, static_cast<std::size_t>(queued));
}

template<class SerialPort>
std::size_t writeBytes(SerialPort& port, const std::uint8_t* data, std::size_t size) {
  if (!data || !size) return 0;
  const int room = port.availableForWrite();
  if (room <= 0) return room < 0 ? SIZE_MAX : 0;
  return port.write(data, std::min({size, consoleChunk, static_cast<std::size_t>(room)}));
}

}  // namespace tmp11x_arduino
