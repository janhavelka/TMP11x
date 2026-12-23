#include "read_temperature.h"

#include "TMP11x/CommandTable.h"
#include "TMP11x/Version.h"

#include <array>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <string_view>

namespace {

// One simulated continuous sensor at 0x48. Replace these callbacks and
// their context with the application's bounded I2C transport on a board.
struct SensorBus {
  std::array<std::uint16_t, 16> words{};
  unsigned writes{};
  std::uint32_t clockMs{};

  static TMP11x::Status write(std::uint8_t address, const std::uint8_t* tx, std::size_t length,
                              std::uint32_t timeoutMs, void* context) {
    if (address != 0x48 || !timeoutMs || length != 3 || tx[0] < 1 || tx[0] > 3)
      return TMP11x::Status::Error(TMP11x::Err::I2C_ERROR, "Unexpected profile write");
    auto& bus = *static_cast<SensorBus*>(context);
    bus.words[tx[0]] = static_cast<std::uint16_t>((tx[1] << 8) | tx[2]);
    ++bus.writes;
    return TMP11x::Status::Ok();
  }

  static TMP11x::Status read(std::uint8_t address, const std::uint8_t* tx, std::size_t txLength,
                             std::uint8_t* rx, std::size_t rxLength, std::uint32_t timeoutMs, void* context) {
    auto& bus = *static_cast<SensorBus*>(context);
    if (address != 0x48 || !timeoutMs || txLength != 1 || rxLength != 2 || tx[0] >= bus.words.size())
      return TMP11x::Status::Error(TMP11x::Err::I2C_ERROR, "Unexpected register read");
    const auto word = bus.words[tx[0]];
    rx[0] = static_cast<std::uint8_t>(word >> 8);
    rx[1] = static_cast<std::uint8_t>(word);
    if (tx[0] == 0) bus.words[1] &= 0xDFFF;  // TEMP acknowledges DATA_READY.
    if (tx[0] == 1) bus.words[1] &= 0x1FFF;  // Alert-mode CONFIG also acknowledges HIGH and LOW.
    return TMP11x::Status::Ok();
  }
};

bool measure(TMP11x::Config binding) {
  SensorBus bus;
  const bool family116 = binding.model == TMP11x::Model::TMP116 || binding.model == TMP11x::Model::TMP116N;
  bus.words[15] = family116 ? 0x1116 : 0x2117;  // Compatible family only. The caller selected the BOM.
  bus.words[0] = 0xFF80;  // Stored -1 C, no evidence of a new conversion.
  binding.timeUser = &bus;
  // Simulate a ticking clock even during synchronous startup.
  binding.nowMs = [](void* user) { return static_cast<SensorBus*>(user)->clockMs++; };
  binding.settings.limits.highCounts = 24 * 128;

  TMP11x::TMP11x sensor;
  TMP11x::Sample sample;
  // First check the refusal without transport, then supply it.
  if (!tmp11x_example::initializeAndReadLatest(sensor, binding, sample).is(TMP11x::Err::INVALID_CONFIG))
    return false;
  binding.i2cUser = &bus;
  binding.i2cWrite = SensorBus::write;
  binding.i2cWriteRead = SensorBus::read;
  if (!tmp11x_example::initializeAndReadLatest(sensor, binding, sample).ok() ||
      sample.celsius != -1.0 || sample.freshConversion || !sample.timestampValid || bus.writes != 4)
    return false;

  // Script READY just after the nominal one-second wait. On a board the
  // owner waits without holding the bus and the sensor sets its own flags.
  std::uint32_t waitedMs = 0;
  const auto waitMs = [&](std::uint32_t ms) {
    bus.clockMs += ms;
    waitedMs += ms;
    if (waitedMs == 1005) {
      bus.words[0] = 0x0C80;
      bus.words[1] |= 0xA000;
    }
  };
  const auto fresh = tmp11x_example::readNextFresh(sensor, binding, 2500, waitMs, sample);
  if (!fresh.ok() || !sample.freshConversion || sample.celsius != 25.0 ||
      sample.configTrust != TMP11x::ConfigTrust::VERIFIED || bus.words[1] != 0x0220)
    return false;
  TMP11x::AlertStatus events;
  if (!sensor.takeAlertEvents(events).ok() || !events.pendingHigh || events.pendingLow || events.possibleLoss)
    return false;
  return sensor.unbind().ok() && !sensor.isBound() && bus.writes == 4;
}

}  // namespace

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
  TMP11x::Config binding;
  binding.i2cAddress = 0x48;
  for (const auto model : {TMP11x::Model::TMP116, TMP11x::Model::TMP116N, TMP11x::Model::TMP117,
                           TMP11x::Model::TMP117M, TMP11x::Model::TMP117N, TMP11x::Model::TMP119}) {
    binding.model = model;
    if (!measure(binding)) return EXIT_FAILURE;
  }
  const char* linked = TMP11x::version();
  if (linked == nullptr || std::string_view{linked} != TMP11x::VERSION) {
    return EXIT_FAILURE;
  }
  std::puts(linked);
  return EXIT_SUCCESS;
}
