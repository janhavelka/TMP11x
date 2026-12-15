#pragma once

#include "BusFrames.h"
#include "Tmp11xCli.h"

namespace tmp11x_cli {

// Keep the declaration in the same object as the target string used by
// version so the linker retains both, even with section garbage collection.
struct ObservationProfile {
  static constexpr Protocol protocol = Protocol::V2;
  static constexpr tmp11x_example::BusFrames frames{};
  std::uint8_t mask;
  std::uint32_t hz;
  char target[16]{};
  char declaration[128]{};

  template<std::size_t B, std::size_t T, std::size_t P>
  constexpr ObservationProfile(const char (&backend)[B], const char (&chip)[T], const char (&profile)[P],
                               std::uint8_t addressMask, std::uint32_t busHz)
      : mask(addressMask), hz(busHz) {
    static_assert(T <= sizeof target && B + T + P <= 36, "Observation image names too long");
    for (std::size_t i = 0; i < T; ++i) target[i] = chip[i];
    std::size_t pos = 0;
    auto append = [&](const char* text) {
      while (*text) declaration[pos++] = *text++;
    };
    auto number = [&](std::uint32_t value) {
      std::uint32_t divisor = 1;
      while (value / divisor >= 10) divisor *= 10;
      for (; divisor; divisor /= 10) declaration[pos++] = static_cast<char>('0' + value / divisor % 10);
    };
    append("TMP11X-CLI:");
    number(static_cast<unsigned>(protocol));
    append(":");
    append(backend);
    append(":");
    append(target);
    append(":");
    append(profile);
    append(":");
    number(mask);
    append(":");
    number(hz);
    append(":addressed-reset,observe,trace,trigger-only,volatile-cycle");
  }

  Platform platform() const {
    Platform result{};
    result.protocol = protocol;
    result.target = target;
    result.busHz = hz;
    return result;
  }
};

static_assert(!ObservationProfile::frames.generalCallReset && !ObservationProfile::frames.alertResponse &&
              !ObservationProfile::frames.retainedTemperature && !ObservationProfile::frames.scratchWrite &&
              !ObservationProfile::frames.sessionWrite, "Ordinary profiles forbid optional bus frames");

}  // namespace tmp11x_cli
