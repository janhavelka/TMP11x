#include "read_temperature.h"

#include "TMP11x/CommandTable.h"
#include "TMP11x/Version.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <string_view>

int main() {
  TMP11x::TMP11x sensor;
  const TMP11x::HealthSnapshot health = sensor.healthSnapshot();
  if (health.state != TMP11x::DriverState::UNINIT || health.initialized || sensor.isOnline() ||
      health.totalSuccess != 0 || health.totalFailures != 0 || !health.lastError.ok() ||
      health.lastSuccessMsValid || health.lastErrorMsValid) {
    return EXIT_FAILURE;
  }
  if (TMP11x::command::accessFor(TMP11x::Model::TMP117, TMP11x::command::offset) !=
      TMP11x::command::Access::GUARDED_OFFSET) {
    return EXIT_FAILURE;
  }
  // A standalone host has a clock. Its application must supply the two I2C
  // callbacks and their context before this measurement can reach a device.
  TMP11x::Config binding;
  binding.i2cAddress = 0x48;
  binding.nowMs = [](void*) {
    const auto elapsed = std::chrono::steady_clock::now().time_since_epoch();
    return static_cast<std::uint32_t>(std::chrono::duration_cast<std::chrono::milliseconds>(elapsed).count());
  };
  for (const auto model : {TMP11x::Model::TMP116, TMP11x::Model::TMP116N, TMP11x::Model::TMP117,
                           TMP11x::Model::TMP117M, TMP11x::Model::TMP117N, TMP11x::Model::TMP119}) {
    binding.model = model;
    TMP11x::Sample sample;
    if (!tmp11x_example::initializeAndReadLatest(sensor, binding, sample).is(TMP11x::Err::INVALID_CONFIG)) {
      return EXIT_FAILURE;
    }
  }
  const char* linked = TMP11x::version();
  if (linked == nullptr || std::string_view{linked} != TMP11x::VERSION) {
    return EXIT_FAILURE;
  }
  std::puts(linked);
  return EXIT_SUCCESS;
}
