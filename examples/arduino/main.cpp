#include <Arduino.h>
#include <Wire.h>
#include <driver/gpio.h>
#include <esp_app_desc.h>
#include <esp_random.h>

#include <TMP11x/Temperature.h>
#include <TMP11x/Version.h>
#include "Console.h"
#include "FirmwareRevision.h"
#include "Observation.h"
#include "WireTransport.h"

#include <cstdarg>
#include <cstdio>

// Example wiring on an otherwise unused I2C controller. See board-integration.md.
#ifndef TMP11X_SDA
#define TMP11X_SDA 8
#endif
#ifndef TMP11X_SCL
#define TMP11X_SCL 9
#endif
#ifndef TMP11X_SCL_HZ
#define TMP11X_SCL_HZ 100000
#endif
#ifndef TMP11X_SECOND_SENSOR
#define TMP11X_SECOND_SENSOR 0
#endif

namespace {

namespace demo = tmp11x_arduino;
static_assert(TMP11X_SCL_HZ >= demo::wireTiming::minimumSclHz && TMP11X_SCL_HZ <= 400000U,
              "SCL outside target range (minimum 39063 Hz on S2, 1000 Hz on S3, maximum 400000 Hz)");
template<class Pin>
constexpr bool validWirePin(Pin pin) {
  // Apply the SDK's integer mask to the original pin type before Wire narrows it.
  return pin < SOC_GPIO_PIN_COUNT && GPIO_IS_VALID_OUTPUT_GPIO(pin);
}
static_assert(validWirePin(TMP11X_SDA) && validWirePin(TMP11X_SCL) && TMP11X_SDA != TMP11X_SCL,
              "Choose two distinct output-capable GPIOs on the selected ESP32");
static_assert(TMP11X_SECOND_SENSOR == 0 || TMP11X_SECOND_SENSOR == 1, "Use 0 or 1 for the second sensor");

struct Clock {
  std::uint32_t operator()() const { return millis(); }
};

Clock clockMs;
using Transport = demo::WireTransport<TwoWire, Clock>;
Transport bus(Wire, clockMs, TMP11X_SCL_HZ);
TMP11x::TMP11x primary;
#if TMP11X_SECOND_SENSOR
TMP11x::TMP11x secondary;
#endif

// Keep the one-time observations for a console attached after boot.
char output[1536];
std::size_t used = 0;
std::size_t sent = 0;
std::uint64_t session;

void append(const char* fmt, ...) {
  const auto room = sizeof(output) - used;
  va_list args;
  va_start(args, fmt);
  const int count = vsnprintf(output + used, room, fmt, args);
  va_end(args);
  if (count < 0 || static_cast<std::size_t>(count) >= room) {
    constexpr char error[] = "Observation output overflow\n";
    memcpy(output, error, sizeof(error));
    used = sizeof(error) - 1;
    return;
  }
  used += static_cast<std::size_t>(count);
}

void reportSensor(TMP11x::TMP11x& sensor, std::uint8_t address) {
  TMP11x::Config binding{};
  binding.model = TMP11x::Model::TMP117;
  binding.i2cAddress = address;
  binding.i2cUser = &bus;
  binding.i2cWrite = Transport::write;
  binding.i2cWriteRead = Transport::writeRead;
  binding.nowMs = [](void*) -> std::uint32_t { return clockMs(); };
  binding.i2cTimeoutMs = 1000;
  const auto obs = demo::observe(sensor, binding);
  append("BOM=TMP117 addr=0x%02X step=%s status=%s detail=%ld", unsigned(address), obs.step,
         TMP11x::errorName(obs.status.code), static_cast<long>(obs.status.detail));
  if (obs.identity.rawValid) {
    append(" ID=0x%04X compatible=%u", unsigned(obs.identity.raw), unsigned(obs.identity.compatible));
    if (obs.identity.revisionValid) append(" rev=%u", unsigned(obs.identity.revision));
  }
  if (obs.config) {
    append(" CONFIG=0x%04X READY_at_CONFIG=%u clear_mask=0x%04X",
           unsigned(obs.config->raw), unsigned((obs.config->raw & TMP11x::command::dataReady) != 0),
           unsigned(obs.config->readClearMask));
  }
  if (obs.temperature) {
    const auto counts = TMP11x::temperature::decodeCounts(obs.temperature->raw);
    append(" TEMP=0x%04X stored_C=%.7f fresh=unknown clear_mask=0x%04X",
           unsigned(obs.temperature->raw), TMP11x::temperature::toCelsius(counts), unsigned(obs.temperature->readClearMask));
  }
  if (!obs.status.ok() && (strcmp(obs.step, "TEMP") == 0 || strcmp(obs.step, "CONFIG") == 0)) {
    append(" flags_may_have_been_acknowledged");
  }
  append("\n");
}

}  // namespace

void setup() {
  Serial.begin(115200);
  Serial.setTxTimeoutMs(0);
  esp_fill_random(&session, sizeof(session));
  char imageId[65]{};
  const auto& digest = esp_app_get_description()->app_elf_sha256;
  constexpr char hex[] = "0123456789abcdef";
  for (std::size_t i = 0; i < sizeof(digest); ++i) {
    imageId[2 * i] = hex[digest[i] >> 4];
    imageId[2 * i + 1] = hex[digest[i] & 15];
  }
  append("Observation firmware source=%s target=%s elf=%s boot=%016llX library=%s\n",
         TMP11X_SOURCE_REVISION, CONFIG_IDF_TARGET, imageId, static_cast<unsigned long long>(session), TMP11x::version());
  if (Wire.begin(TMP11X_SDA, TMP11X_SCL, TMP11X_SCL_HZ)) {
    reportSensor(primary, 0x48);
#if TMP11X_SECOND_SENSOR
    reportSensor(secondary, 0x49);
#endif
  } else {
    append("Wire initialization failed\n");
  }
  const auto xfer = bus.snapshot();
  append("Attempts since boot pointer=%lu data_write=%lu read=%lu other=%lu saturated=%u\n",
         static_cast<unsigned long>(xfer.pointerWrites), static_cast<unsigned long>(xfer.dataWrites),
         static_cast<unsigned long>(xfer.reads), static_cast<unsigned long>(xfer.otherTransfers), unsigned(xfer.saturated));
}

void loop() {
  if (sent == used) return;
#if ARDUINO_USB_MODE
  // S3 HWCDC accepts disconnected writes by evicting old data.
  if (!Serial) return;
#endif
  sent += demo::writeBytes(Serial, reinterpret_cast<const std::uint8_t*>(output + sent), used - sent);
}
