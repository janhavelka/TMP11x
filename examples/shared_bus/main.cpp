#include "Consumer.h"

#include <array>
#include <cstdio>

namespace {
using TMP11x::Err;
using TMP11x::Status;

// Two isolated channels deliberately use the same strapped address. The host
// supplies a scripted conversion event for each commanded shot. Wall time,
// electrical behavior and silicon accuracy require a separate fixture.
struct HostChannels {
  using Handle = unsigned;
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
  static Status invalid() { return Status::Error(Err::I2C_ERROR, "Unexpected host transfer"); }
  Status selectMask(const std::uint8_t* value, int ms) {
    if (ms <= 0 || (*value != 1 && *value != 2)) return invalid();
    mask = *value;
    return Status::Ok();
  }
  Status write(Handle addr, const std::uint8_t* frame, int ms) {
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
}  // namespace

int run(bool paired) {
  HostChannels hw;
  using tmp11x_shared::Endpoint;
  const Endpoint first{0x48, paired ? 0 : -1};
  const Endpoint second = paired ? Endpoint{0x48, 1} : Endpoint{0, -1};
  if (!paired) hw.mask = 1;  // A single, directly wired sensor in this host scenario.
  tmp11x_shared::SharedBus<HostChannels> bus(hw, paired ? 0x70 : -1, 1);
  tmp11x_shared::Consumer<HostChannels> app(bus, first, second);
  if (!app.bind() || !app.start()) return 1;
  for (unsigned turn = 0; turn < 12000 && !app.done(); ++turn) {
    app.poll();
    hw.clockUs += 1000;
  }
  bool valid = app.ok() && app.deviceCount() == (paired ? 2U : 1U);
  for (unsigned i = 0; i < app.deviceCount(); ++i) {
    const auto& reading = app.receipt(i);
    std::printf("channel=%d status=%s detail=%ld celsius=%.3f owner_ms=%lu fresh=%d\n",
                i == 0 ? first.channel : second.channel, reading.status, static_cast<long>(reading.detail), reading.celsius,
                static_cast<unsigned long>(reading.observedAtMs), int(reading.freshConversion));
    valid = valid && reading.hasSample && reading.timestampValid && reading.freshConversion &&
            reading.celsius == (i == 0 ? 25.0 : -1.0) && hw.channels[i].shots == 1;
  }
  valid = valid && (paired ? bus.snapshot().muxWrites > 1 : bus.snapshot().muxWrites == 0);
  return valid ? 0 : 1;
}

int main() {
#if !TMP11X_WITH_TMP1X2
  if (run(false)) return 1;
#endif
  return run(true);
}
