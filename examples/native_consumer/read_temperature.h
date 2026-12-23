#pragma once

#include <TMP11x/TMP11x.h>
#include <TMP11x/Timing.h>

namespace tmp11x_example {

// The application supplies its bus callbacks, clock and BOM model in binding.
// Call once at startup with stable power and exclusive access to this sensor.
// Subsequent readLatest() calls can reuse the initialized device.
inline TMP11x::Status initializeAndReadLatest(TMP11x::TMP11x& sensor, const TMP11x::Config& binding,
                                              TMP11x::Sample& out) {
  const auto initialized = sensor.begin(binding);
  if (!initialized.ok()) return initialized;
  return sensor.readLatest(out);
}

// Call after a TEMP read on this same verified continuous binding. The owner
// supplies a bounded wait that advances the bound clock and leaves the bus free.
template<class WaitMs>
TMP11x::Status readNextFresh(TMP11x::TMP11x& sensor, const TMP11x::Config& binding,
                             std::uint32_t timeoutMs, WaitMs waitMs, TMP11x::Sample& out) {
  const auto settings = sensor.desiredSettings();
  if (!binding.nowMs || settings.mode != TMP11x::Mode::CONTINUOUS)
    return TMP11x::Status::Error(TMP11x::Err::INVALID_CONFIG, "Continuous mode and clock required");
  if (!timeoutMs || timeoutMs > INT32_MAX)
    return TMP11x::Status::Error(TMP11x::Err::INVALID_PARAM, "Use a bounded positive timeout");
  TMP11x::ConversionTiming timing;
  const auto status = TMP11x::getConversionTiming(binding.model, settings.cycle, settings.averaging, timing);
  if (!status.ok()) return status;

  const auto now = [&] { return binding.nowMs(binding.timeUser); };
  const auto start = now();
  std::uint32_t elapsed = 0;
  auto delayMs = (timing.nominalPeriodUs + 999u) / 1000u;
  // One try can require EEPROM_UL, CONFIG and TEMP, each with its own cap.
  const auto reserveMs = 3ull * binding.i2cTimeoutMs;
  while (reserveMs + elapsed + delayMs < timeoutMs) {
    waitMs(delayMs);
    const auto woke = now() - start;
    if (woke < elapsed + delayMs)
      return TMP11x::Status::Error(TMP11x::Err::WORK_LIMIT, "Wait returned early");
    if (woke + reserveMs >= timeoutMs) break;
    TMP11x::Sample sample;
    const auto read = sensor.tryReadFresh(sample);
    elapsed = now() - start;
    if (elapsed >= timeoutMs) break;
    if (read.ok()) out = sample;
    if (!read.is(TMP11x::Err::MEASUREMENT_NOT_READY)) return read;
    delayMs = 5;
  }
  return TMP11x::Status::Error(TMP11x::Err::OPERATION_TIMEOUT, "No time for another fresh read");
}

}  // namespace tmp11x_example
