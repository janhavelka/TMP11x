#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace tmp11x_arduino {

// Each call handles at most one USB packet. The caller retains unsent bytes.
inline constexpr std::size_t consoleChunk = 64;

template<class SerialPort>
std::size_t readBytes(SerialPort& port, std::uint8_t* out, std::size_t capacity) {
  std::size_t used = 0;
  if (!out) return used;
  while (used < std::min(capacity, consoleChunk) && port.available() > 0) {
    const int value = port.read();
    if (value < 0) break;
    out[used++] = static_cast<std::uint8_t>(value);
  }
  return used;
}

template<class SerialPort>
std::size_t writeBytes(SerialPort& port, const std::uint8_t* data, std::size_t size) {
  if (!data || !size) return 0;
  const int room = port.availableForWrite();
  if (room <= 0) return 0;
  return port.write(data, std::min({size, consoleChunk, static_cast<std::size_t>(room)}));
}

}  // namespace tmp11x_arduino
