#pragma once

#include <TMP11x/CommandTable.h>
#include <TMP11x/TMP11x.h>

#include <cstdint>
#include <optional>

namespace tmp11x_arduino {

/// One fixed diagnostic sequence. A failed step preserves earlier observations.
struct Observation {
  TMP11x::Status status;
  TMP11x::IdentityInfo identity;
  std::optional<TMP11x::RegisterObservation> config;
  std::optional<TMP11x::RegisterObservation> temperature;
  const char* step = "bind";
  std::uint16_t possibleReadClearMask{};  ///< Flags the failed step may have acknowledged.
};

/// Bind a dedicated instance and read ID, CONFIG and TEMP in order without
/// initialization writes. Use the example's 1000 ms callback budget for Wire.
/// CONFIG may acknowledge alerts and READY. TEMP can clear READY and gives
/// the stored value only, with no proof of a new conversion.
inline Observation observe(TMP11x::TMP11x& sensor, const TMP11x::Config& binding) {
  Observation result{};
  result.status = sensor.bind(binding);
  if (!result.status.ok()) return result;
  result.step = "ID";
  result.status = sensor.readIdentity(result.identity);
  if (!result.status.ok()) return result;

  TMP11x::RegisterObservation word{};
  result.step = "CONFIG";
  result.status = sensor.readRegister(TMP11x::command::config, word);
  if (!result.status.ok()) {
    // Without a complete CONFIG word, the comparator mode is unknown.
    result.possibleReadClearMask = TMP11x::command::highFlag | TMP11x::command::lowFlag |
                                   TMP11x::command::dataReady;
    return result;
  }
  result.config = word;
  result.step = "TEMP";
  result.status = sensor.readRegister(TMP11x::command::temperature, word);
  if (result.status.ok()) result.temperature = word;
  else result.possibleReadClearMask = TMP11x::command::dataReady;
  return result;
}

}  // namespace tmp11x_arduino
