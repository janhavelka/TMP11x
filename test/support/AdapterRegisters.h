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

inline bool mappedWords(const TMP11x::Config& c) {
  const std::uint8_t frame[]{7, 0xFE, 0x80};
  std::uint8_t rx[2]{};
  if (!c.i2cWriteRead(c.i2cAddress, frame, 1, rx, 2, 1000, c.i2cUser).ok()) return false;
  if (c.model == TMP11x::Model::TMP116 || c.model == TMP11x::Model::TMP116N) return true;
  return c.i2cWrite(c.i2cAddress, frame, 3, 1000, c.i2cUser).ok();
}

}  // namespace adapter_test
