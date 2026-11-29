#pragma once

#include <TMP11x/TMP11x.h>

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

}  // namespace tmp11x_example
