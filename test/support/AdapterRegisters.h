#pragma once

#include <TMP11x/Config.h>
#include <initializer_list>

namespace adapter_test {

// Exercise the installed callbacks directly, bypassing the core's write guards.
// The caller also checks that no controller or selector work took place.
inline bool refusesProtectedFrames(const TMP11x::Config& c) {
  using TMP11x::Err;
  const auto refused = [&](std::uint8_t address, std::uint8_t pointer, std::uint8_t low) {
    const std::uint8_t frame[]{pointer, 0x80, low};
    return c.i2cWrite(address, frame, 3, 1000, c.i2cUser).is(Err::INVALID_PARAM);
  };
  for (auto pointer : {0, 4, 5, 6, 8, 9, 15, 0x17, 0xFF}) {
    if (!refused(c.i2cAddress, static_cast<std::uint8_t>(pointer), 0)) return false;
  }
  // An OFFSET-capable binding cannot carry its policy to another BOM address.
  if (!refused(c.i2cAddress ^ 1U, 7, 0)) return false;
  if (c.model == TMP11x::Model::TMP116 || c.model == TMP11x::Model::TMP116N) {
    const std::uint8_t reset[]{1, 0, 2};
    if (!refused(c.i2cAddress, 7, 0) ||
        !c.i2cWrite(c.i2cAddress, reset, 3, 1000, c.i2cUser).is(Err::INVALID_PARAM)) return false;
  }
  for (const std::uint8_t address : {0, 0x0C}) {
    const std::uint8_t pointer = 0;
    std::uint8_t word[2]{};
    if (c.i2cWrite(address, &pointer, 1, 1000, c.i2cUser).ok() ||
        c.i2cWriteRead(address, &pointer, 1, word, 2, 1000, c.i2cUser).ok()) return false;
    const std::uint8_t limit[]{2, 0, 0};
    if (c.i2cWrite(address, limit, 3, 1000, c.i2cUser).ok()) return false;
  }
  return true;
}

// The retained S3 profile permits exactly one additional frame shape.
inline bool retainedOnly(const TMP11x::Config& c) {
  if (!c.i2cReceive || c.receiveScope != TMP11x::ReceiveScope::RETAINED_TEMP_ONLY ||
      c.i2cGeneralCall || c.i2cScratchWrite || c.i2cSessionWrite || !refusesProtectedFrames(c)) return false;
  std::uint8_t rx[2]{};
  std::size_t count = 9;
  const auto refused = [&](std::uint8_t address, std::size_t length) {
    return !c.i2cReceive(address, rx, length, count, 1000, c.i2cUser).ok() && count == 0;
  };
  return refused(0x0C, 1) && refused(0x48, 2) && refused(0x4B, 1) &&
         c.i2cReceive(0x4B, rx, 2, count, 1000, c.i2cUser).ok() && count == 2;
}

inline bool mappedWords(const TMP11x::Config& c) {
  const std::uint8_t frame[]{7, 0xFE, 0x80};
  std::uint8_t rx[2]{};
  if (!c.i2cWriteRead(c.i2cAddress, frame, 1, rx, 2, 1000, c.i2cUser).ok()) return false;
  if (c.model == TMP11x::Model::TMP116 || c.model == TMP11x::Model::TMP116N) return true;
  return c.i2cWrite(c.i2cAddress, frame, 3, 1000, c.i2cUser).ok();
}

inline bool scratchPointer(TMP11x::Model model, unsigned pointer) {
  const bool four = model == TMP11x::Model::TMP116 || model == TMP11x::Model::TMP116N;
  return pointer == 5 || pointer == 6 || (four && pointer == 7) || pointer == 8;
}

// Neither the ordinary callback on an enabled bus nor a copied scratch
// callback on a disabled bus can authorize protected data writes.
inline bool refusesInvalidScratchFrames(const TMP11x::Config& c, const TMP11x::Config& disabled) {
  const auto write = c.i2cScratchWrite;
  if (!write || disabled.i2cScratchWrite || !refusesProtectedFrames(c)) return false;
  const auto addr = c.i2cAddress;
  const std::uint8_t valid[]{5, 0xFE, 0x80, 0};
  if (!write(addr, valid, 3, 1000, disabled.i2cUser).is(TMP11x::Err::I2C_NOT_STARTED) ||
      !write(addr, valid, 3, 1, c.i2cUser).is(TMP11x::Err::I2C_NOT_STARTED)) return false;
  if (write(addr ^ 1U, valid, 3, 1000, c.i2cUser).ok() ||
      write(addr, nullptr, 3, 1000, c.i2cUser).ok() ||
      write(addr, valid, 2, 1000, c.i2cUser).ok() ||
      write(addr, valid, 4, 1000, c.i2cUser).ok()) return false;
  for (unsigned pointer = 0; pointer < 256; ++pointer) {
    if (scratchPointer(c.model, pointer)) continue;
    const std::uint8_t frame[]{static_cast<std::uint8_t>(pointer), 0x80, 0};
    if (write(addr, frame, 3, 1000, c.i2cUser).ok()) return false;
  }
  const std::uint8_t relock[]{4, 0, 0};
  return !write(addr, relock, 3, 1000, c.i2cUser).ok();
}

inline bool refusesInvalidSessionFrames(const TMP11x::Config& c, const TMP11x::Config& disabled) {
  const auto write = c.i2cSessionWrite;
  if (!write || disabled.i2cSessionWrite || c.i2cScratchWrite || !refusesProtectedFrames(c)) return false;
  const auto addr = c.i2cAddress;
  const std::uint8_t unlock[]{4, 0x80, 0, 0};
  if (!write(addr, unlock, 3, 1000, disabled.i2cUser).is(TMP11x::Err::I2C_NOT_STARTED) ||
      !write(addr, unlock, 3, 1, c.i2cUser).is(TMP11x::Err::I2C_NOT_STARTED) ||
      write(addr ^ 1U, unlock, 3, 1000, c.i2cUser).ok() ||
      write(addr, nullptr, 3, 1000, c.i2cUser).ok() ||
      write(addr, unlock, 2, 1000, c.i2cUser).ok() ||
      write(addr, unlock, 4, 1000, c.i2cUser).ok()) return false;
  for (unsigned pointer = 0; pointer < 256; ++pointer) {
    if (pointer >= 1 && pointer <= 8) continue;
    const std::uint8_t frame[]{static_cast<std::uint8_t>(pointer), 0x80, 0};
    if (write(addr, frame, 3, 1000, c.i2cUser).ok()) return false;
  }
  for (unsigned word = 0; word <= 0xFFFF; ++word) {
    std::uint8_t frame[]{4, static_cast<std::uint8_t>(word >> 8), static_cast<std::uint8_t>(word)};
    if (word != 0x8000 && write(addr, frame, 3, 1000, c.i2cUser).ok()) return false;
    frame[0] = 1;
    if ((word & 0xFC03) != 0x0400 && write(addr, frame, 3, 1000, c.i2cUser).ok()) return false;
  }
  return true;
}

inline bool sessionFrames(const TMP11x::Config& c) {
  for (const std::uint8_t pointer : {4, 2, 3, 5, 6, 7, 8, 1}) {
    const std::uint8_t frame[]{pointer, static_cast<std::uint8_t>(pointer == 1 ? 0x04 : 0x80), 0};
    if (!c.i2cSessionWrite(c.i2cAddress, frame, 3, 1000, c.i2cUser).ok()) return false;
  }
  return true;
}

}  // namespace adapter_test
