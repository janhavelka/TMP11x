#pragma once

#include "BusFrames.h"
#include "Tmp11xCli.h"

#include <string_view>

namespace tmp11x_cli {

// Keep the declaration in the same object as the target string used by
// version so the linker retains both, even with section garbage collection.
struct ObservationProfile {
  static constexpr Protocol protocol = Protocol::V2;
  tmp11x_example::BusFrames frames{};
  std::uint8_t mask;
  std::uint32_t hz;
  char target[16]{};
  char declaration[192]{};

  template<std::size_t B, std::size_t T, std::size_t P>
  constexpr ObservationProfile(const char (&backend)[B], const char (&chip)[T], const char (&profile)[P],
                               std::uint8_t addressMask, std::uint32_t busHz)
      : mask(addressMask), hz(busHz) {
    static_assert(T <= sizeof target && B + T + P <= 36, "Observation image names too long");
    frames.retainedTemperature = std::string_view(profile) == "retained";
    frames.scratchWrite = std::string_view(profile) == "dedicated";
    const bool reset = std::string_view(profile) == "program-reset";
    if (std::string_view(profile) == "program" || reset) {
      if (!TMP11X_CLI_DIRECT_PROGRAM) return;
      frames.sessionWrite = true;
    }
    frames.generalCallReset = reset || std::string_view(profile) == "broadcast";
    frames.alertResponse = std::string_view(profile) == "ara";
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
    append(":addressed-reset");
    if (frames.alertResponse) append(",alert-response");
    if (frames.generalCallReset) append(",general-call-reset");
    if (frames.sessionWrite) append(",nonvolatile");
    append(",observe");
    if (frames.retainedTemperature) append(",retained-temp");
    if (frames.scratchWrite) append(",scratch-write");
    append(",trace");
    if (frames.scratchWrite || frames.sessionWrite) append(",traceability-loss");
    append(",trigger-only,volatile-cycle");
  }

  // Only the owner exchange can start a PROGRAM image. Never let it
  // through the observation entry point, even with matching settings.
  constexpr bool validProgram() const {
    return TMP11X_CLI_DIRECT_PROGRAM && frames.matchesProgram(TMP11X_CLI_PROGRAM_RESET) &&
           std::string_view(target) == "esp32s3" && mask == 8 && hz == 100000;
  }

  constexpr bool validFrames() const {
    if (!target[0] || TMP11X_CLI_PROGRAM || TMP11X_CLI_SEGMENT) return false;
    if (frames.generalCallReset != TMP11X_CLI_BROADCAST || frames.alertResponse != TMP11X_CLI_ARA ||
        frames.sessionWrite || frames.scratchWrite != TMP11X_CLI_SCRATCH) return false;
    return (!frames.retainedTemperature && !TMP11X_CLI_DEDICATED) ||
           (std::string_view(target) == "esp32s3" && mask == 8 && hz == 100000);
  }

  // Adapter totals stay inclusive for other consumers. The CLI separates
  // segment traffic here and retained TEMP at the protocol boundary.
  template<class Attempts>
  static Counters counters(const Attempts& c, std::uint32_t muxWrites) {
    Counters result{c.pointerWrites, c.dataWrites - c.generalCalls, c.reads - c.alertResponses,
                    muxWrites, c.saturated, c.retainedReads};
#if TMP11X_CLI_HAS_SEGMENT || TMP11X_CLI_PROGRAM_RESET
    result.generalCalls = c.generalCalls;
    result.alertResponses = c.alertResponses;
#endif
    return result;
  }

  Platform platform() const {
    Platform result{};
    result.protocol = protocol;
    result.target = target;
    result.busHz = hz;
    return result;
  }
};

}  // namespace tmp11x_cli
