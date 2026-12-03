#include <Arduino.h>
#include <Wire.h>
#include <driver/gpio.h>
#include <esp_app_desc.h>
#include <esp_random.h>
#if !ARDUINO_USB_MODE
#include <USB.h>
#include <USBCDC.h>
#include <esp32-hal-tinyusb.h>
static_assert(!ARDUINO_USB_CDC_ON_BOOT, "The CLI owns the S2 CDC receive FIFO");
#endif

#include "../common/CliConsole.h"
#include "Console.h"
#include "FirmwareRevision.h"
#include "WireTransport.h"

#include <optional>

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
TMP11x::TMP11x sensor;
TMP11x::Config binding;
std::optional<tmp11x_cli::Cli> cli;
tmp11x_cli::CliConsole console;
char imageId[65];

struct SerialPort {
  std::size_t readBytes(std::uint8_t* bytes, std::size_t count) {
#if ARDUINO_USB_MODE
    return demo::readBytes(Serial, bytes, count);
#else
    // TinyUSB leaves OUT data in its FIFO until there is room for another packet.
    return tud_ready() ? tud_cdc_n_read(0, bytes, count) : 0;
#endif
  }
  std::size_t writeBytes(const char* bytes, std::size_t count) {
#if ARDUINO_USB_MODE
    // S3 HWCDC accepts disconnected writes by evicting old data.
    if (!Serial) return 0;
    return demo::writeBytes(Serial, reinterpret_cast<const std::uint8_t*>(bytes), count);
#else
    if (!tud_ready()) return 0;
    // With DTR low TinyUSB permits overwriting a full TX FIFO. Respect its space.
    const auto room = tud_cdc_n_write_available(0);
    const auto accepted = tud_cdc_n_write(0, bytes, std::min<std::size_t>(room, count));
    tud_cdc_n_write_flush(0);
    return accepted;
#endif
  }
} port;

}  // namespace

void setup() {
#if ARDUINO_USB_MODE
  Serial.begin(115200);
  Serial.setTxTimeoutMs(0);
#else
  // The descriptor constructor registers CDC interface zero. USBCDC::begin()
  // would install a second RX queue that can drop the suffix of a USB packet.
  static USBCDC cdcDescriptor(0);
  USB.begin();
#endif
  std::uint64_t session{};
  do { esp_fill_random(&session, sizeof(session)); } while (!session);
  tmp11x_cli::formatImageDigest(esp_app_get_description()->app_elf_sha256, imageId);
  tmp11x_cli::Platform platform{};
  platform.session = session;
  platform.firmware = TMP11X_SOURCE_REVISION;
  platform.build = imageId;
  platform.target = CONFIG_IDF_TARGET;
  platform.busHz = TMP11X_SCL_HZ;
  platform.bindMask = 0;
  platform.counters = [](void*) {
    const auto c = bus.snapshot();
    return tmp11x_cli::Counters{c.pointerWrites, c.dataWrites, c.reads, 0, c.saturated};
  };
  if (Wire.begin(TMP11X_SDA, TMP11X_SCL, TMP11X_SCL_HZ)) {
    binding.model = TMP11x::Model::TMP117;
    binding.i2cAddress = 0x48;
    binding.i2cUser = &bus;
    binding.i2cWrite = Transport::write;
    binding.i2cWriteRead = Transport::writeRead;
    binding.nowMs = [](void*) -> std::uint32_t { return clockMs(); };
    binding.i2cTimeoutMs = 1000;
    if (sensor.bind(binding).ok()) {
      platform.discoveryBinding = &binding;
      platform.bindMask = platform.discoverMask = TMP11X_SECOND_SENSOR ? 3 : 1;
    }
  }
  cli.emplace(sensor, platform);
}

void loop() {
  console.turn(*cli, port);
}
