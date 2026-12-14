#pragma once

#include <TMP11x/Status.h>

#include <array>
#include <cstdint>

namespace tmp11x_shared {

// Two isolated channels deliberately use the same strapped address. The host
// supplies a scripted conversion event for each commanded shot. Wall time,
// electrical behavior and silicon accuracy require a separate fixture.
struct HostChannels {
  using Handle = unsigned;
  using Status = TMP11x::Status;
  std::uint64_t clockUs{};
  std::uint64_t nowUs() const { return clockUs; }
  Handle device(std::uint8_t addr) const { return addr == 0x48 ? addr : 0; }
  std::uint8_t mask{};
  struct Channel {
    std::array<std::uint16_t, 16> words{};
    std::uint64_t readyAtUs{};
    unsigned shots{};
  } channels[2];

  HostChannels() {
    for (auto& ch : channels) ch.words[15] = 0x2117;
#if TMP11X_WITH_TMP1X2
    // TMP102 in normal format, already in shutdown with its previous shot complete.
    channels[1].words[1] = 0xE1A0;
#endif
  }
  static Status invalid() { return Status::Error(TMP11x::Err::I2C_ERROR, "Unexpected host transfer"); }
  Status selectMask(const std::uint8_t* value, int ms) {
    if (ms <= 0 || (*value != 1 && *value != 2)) return invalid();
    mask = *value;
    return Status::Ok();
  }
  // This shot-only host scenario does not authorize any bus commands.
  Status receive(Handle, std::uint8_t*, std::size_t, std::size_t& received, int) {
    received = 0;
    return invalid();
  }
  Status write(Handle addr, const std::uint8_t* frame, std::size_t length, int ms) {
    if (length != 3) return invalid();
    if (addr != 0x48 || !mask || ms <= 0 || frame[0] < 1 || frame[0] > 3) return invalid();
    Channel& ch = channels[mask - 1];
    const auto value = static_cast<std::uint16_t>((frame[1] << 8) | frame[2]);
    ch.words[frame[0]] = value;
    if (frame[0] != 1) return Status::Ok();
#if TMP11X_WITH_TMP1X2
    if (mask == 2) {
      ch.words[1] = (value & 0x1FD0) | 0x6020;
      if ((value & 0x8100) == 0x8100) {
        ++ch.shots;
        ch.readyAtUs = clockUs + 35000;
      } else if (value & 0x0100) {
        ch.words[1] |= 0x8000;
      }
      return Status::Ok();
    }
#endif
    if ((value & 0x0C00) == 0x0C00) {
      ++ch.shots;
      ch.readyAtUs = clockUs + 130000;
    }
    return Status::Ok();
  }
  Status read(Handle addr, const std::uint8_t* ptr, std::uint8_t* rx, int ms) {
    if (addr != 0x48 || !mask || ms <= 0 || *ptr >= 16) return invalid();
    Channel& ch = channels[mask - 1];
#if TMP11X_WITH_TMP1X2
    const bool tmp102 = mask == 2;
#else
    constexpr bool tmp102 = false;
#endif
    if (tmp102 && *ptr > 3) return invalid();
    if (ch.readyAtUs && clockUs >= ch.readyAtUs) {
      ch.readyAtUs = 0;
      ch.words[1] |= tmp102 ? 0x8000 : 0x2000;
      ch.words[0] = mask == 1 ? 0x0C80 : (tmp102 ? 0xFF00 : 0xFF80);
    }
    const auto word = ch.words[*ptr];
    rx[0] = static_cast<std::uint8_t>(word >> 8);
    rx[1] = static_cast<std::uint8_t>(word);
    if (!tmp102 && (*ptr == 0 || *ptr == 1)) ch.words[1] &= 0xDFFF;
    return Status::Ok();
  }
};

}  // namespace tmp11x_shared
