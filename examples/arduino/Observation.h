#pragma once

#include <TMP11x/CommandTable.h>
#include <TMP11x/TMP11x.h>

namespace tmp11x_arduino {

/// One fixed diagnostic sequence. A failed step preserves earlier observations.
struct Observation {
  TMP11x::Status status;
  TMP11x::IdentityInfo identity;
  std::optional<TMP11x::RegisterObservation> config;
  std::optional<TMP11x::RegisterObservation> temperature;
  const char* step = "bind";
};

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
  if (!result.status.ok()) return result;
  result.config = word;
  result.step = "TEMP";
  result.status = sensor.readRegister(TMP11x::command::temperature, word);
  if (result.status.ok()) result.temperature = word;
  return result;
}

}  // namespace tmp11x_arduino
