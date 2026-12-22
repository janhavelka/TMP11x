#include <Arduino.h>
#include <Wire.h>
#include <esp32-hal-i2c.h>
#include <driver/gpio.h>
#include <hal/i2c_ll.h>
#include <esp_app_desc.h>
#include <esp_log.h>
#include <esp_random.h>
#include <esp_timer.h>
#include <soc/spi_pins.h>
#include <soc/usb_pins.h>
#if CONFIG_IDF_TARGET_ESP32S3 && ARDUINO_USB_MODE
#include <esp_rom_sys.h>
#include <esp_rom_uart.h>
extern "C" bool g_usb_print;  // S3 ROM flag that copies ROM printf output to USB Serial/JTAG.
#endif
#if !ARDUINO_USB_MODE
#include <USB.h>
#include <USBCDC.h>
#include <esp32-hal-tinyusb.h>
static_assert(!ARDUINO_USB_CDC_ON_BOOT, "The CLI owns the S2 CDC receive FIFO");
#endif

#include "../common/CliConsole.h"
#include "../common/ObservationProfile.h"
#include "Console.h"
#include "FirmwareRevision.h"
#include "WireTransport.h"

#if TMP11X_PROGRAM_LAYOUT && !TMP11X_CLI_DIRECT_PROGRAM
#error "Never run an observation console on the PROGRAM layout"
#endif
#if TMP11X_CLI_DIRECT_PROGRAM
#include "../esp32/S3ProgramFirmware.h"
#include <esp_private/nullfs.h>
#include <cstring>
#if !ARDUINO_USB_MODE || ARDUINO_USB_CDC_ON_BOOT || !TMP11X_PROGRAM_LAYOUT || !CONFIG_ESP_CONSOLE_UART
#error "PROGRAM requires the S3 PROGRAM partition layout and exclusive USB Serial/JTAG"
#endif
SET_LOOP_TASK_STACK_SIZE(16384);

// The pinned Arduino SDK registers a USB mirror before setup(), even with
// HWCDC off. Redirect that registration before the console opens its FDs.
static bool secondaryRedirected;
extern "C" esp_err_t __real_esp_vfs_register_fs(const char*, const esp_vfs_fs_ops_t*, int, void*);
extern "C" esp_err_t __wrap_esp_vfs_register_fs(const char* path, const esp_vfs_fs_ops_t* ops,
                                                int flags, void* context) {
  if (!path || std::strcmp(path, "/dev/secondary") != 0)
    return __real_esp_vfs_register_fs(path, ops, flags, context);
  const auto status = __real_esp_vfs_register_fs(path, esp_vfs_null_get_vfs(), ESP_VFS_FLAG_STATIC, nullptr);
  secondaryRedirected = status == ESP_OK;
  return status;
}
#endif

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
// ADD0 strap: GND 0x48, V+ 0x49, SDA 0x4A, SCL 0x4B. The optional second sensor is 0x49.
#ifndef TMP11X_ADDRESS
#define TMP11X_ADDRESS 0x48
#endif
#ifndef TMP11X_CLI_PROFILE
#define TMP11X_CLI_PROFILE default
#endif
#define TMP11X_STRINGIFY_IMPL(x) #x
#define TMP11X_STRINGIFY(x) TMP11X_STRINGIFY_IMPL(x)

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
static_assert(TMP11X_SDA != USBPHY_DM_NUM && TMP11X_SDA != USBPHY_DP_NUM &&
              TMP11X_SCL != USBPHY_DM_NUM && TMP11X_SCL != USBPHY_DP_NUM,
              "Reserve GPIO19 and GPIO20 for the native USB console");
// Both board profiles boot from quad SPI flash. Its pads also pass the
// output-capable GPIO test, but Wire would reconfigure the flash bus.
constexpr bool flashPin(int pin) {
  return pin == MSPI_IOMUX_PIN_NUM_CLK || pin == MSPI_IOMUX_PIN_NUM_CS0 ||
         pin == MSPI_IOMUX_PIN_NUM_MISO || pin == MSPI_IOMUX_PIN_NUM_MOSI ||
         pin == MSPI_IOMUX_PIN_NUM_HD || pin == MSPI_IOMUX_PIN_NUM_WP;
}
static_assert(!flashPin(TMP11X_SDA) && !flashPin(TMP11X_SCL),
              "Reserve GPIO27 through GPIO32 for quad SPI flash");
static_assert(TMP11X_SECOND_SENSOR == 0 || TMP11X_SECOND_SENSOR == 1, "Use 0 or 1 for the second sensor");
static_assert(TMP11X_ADDRESS >= 0x48 && TMP11X_ADDRESS <= 0x4B, "Primary address must be 0x48-0x4B");
static_assert(!TMP11X_SECOND_SENSOR || TMP11X_ADDRESS == 0x48, "The second sensor requires primary address 0x48");
// Bind and discovery bit i selects 0x48 + i.
constexpr std::uint8_t addressMask = (1U << (TMP11X_ADDRESS - 0x48)) | (TMP11X_SECOND_SENSOR ? 2U : 0U);
constexpr tmp11x_cli::ObservationProfile profile{"Arduino", CONFIG_IDF_TARGET, TMP11X_STRINGIFY(TMP11X_CLI_PROFILE),
                                               addressMask, TMP11X_SCL_HZ};
#if TMP11X_CLI_DIRECT_PROGRAM
static_assert(profile.validProgram(), "Select the single S3 PROGRAM target at 0x4B and 100 kHz");
#else
static_assert(profile.validFrames(), "Check dedicated CLI flag and direct S3 0x4B 100 kHz profile");
#endif

struct WireBoard {
  std::uint64_t nowUs() const { return esp_timer_get_time(); }
  bool busIdle() const {
    // Synchronous IDF masks transaction interrupts on return. The clear
    // request can be set while BUS_BUSY is low. Treat an asserted request
    // as unsafe even on S2, where it is not a documented completion flag.
    auto* hw = I2C_LL_GET_HW(0);
    return !(hw->int_ena.val & I2C_LL_MASTER_EVENT_INTR) &&
           !hw->scl_sp_conf.scl_rst_slv_en && !i2c_ll_is_bus_busy(hw) &&
           gpio_get_level(static_cast<gpio_num_t>(TMP11X_SCL)) &&
           gpio_get_level(static_cast<gpio_num_t>(TMP11X_SDA));
  }
};

WireBoard board;
using Transport = demo::WireTransport<TwoWire, WireBoard>;
#if !TMP11X_CLI_DIRECT_PROGRAM
// Wire 3.3.11 requestFrom hides timeouts and can inherit nonStop after
// cancelled staging. Use its own I2C0 HAL directly for receive-only frames.
TMP11x::Status receiveOnly(TwoWire&, std::uint8_t address, std::uint8_t* rx,
                           std::size_t len, std::size_t& received, std::uint16_t ms) {
  const auto error = i2cRead(0, address, rx, len, ms, &received);
  if (error == ESP_OK) return TMP11x::Status::Ok();
  return TMP11x::Status::Error(error == ESP_ERR_TIMEOUT ? TMP11x::Err::I2C_TIMEOUT : TMP11x::Err::I2C_ERROR,
                               "Wire HAL receive failed", error);
}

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
#endif

}  // namespace

void setup() {
  // The CLI owns the USB console. Unsolicited SDK or ROM text would split its
  // checksummed records. The pinned S3 libraries mirror the IDF console to USB
  // Serial/JTAG, and the S3 ROM copies ets_printf output to USB while
  // g_usb_print is set. Arduino HAL logs are compiled out with CORE_DEBUG_LEVEL=0.
  esp_log_level_set("*", ESP_LOG_NONE);
#if CONFIG_IDF_TARGET_ESP32S3 && ARDUINO_USB_MODE
  esp_rom_install_channel_putc(1, esp_rom_output_putc);  // ROM printf to UART0 only.
  esp_rom_install_channel_putc(2, nullptr);
  g_usb_print = false;
#endif
#if TMP11X_CLI_DIRECT_PROGRAM
  if (!secondaryRedirected) return;
  tmp11x_cli::runProgram(profile, TMP11X_SOURCE_REVISION,
      [](std::uint8_t, std::uint32_t hz, std::uint64_t session, tmp11x_example::BusFrames frames) -> Transport* {
        if (!demo::beginOwnedWire(Wire, i2cIsInit(0), TMP11X_SDA, TMP11X_SCL, hz)) return nullptr;
        static Transport bus(Wire, board, hz, session, frames);
        return &bus;
      });
#else
#if ARDUINO_USB_MODE
  if (Serial.setRxBufferSize(tmp11x_cli::usbRxCapacity) != tmp11x_cli::usbRxCapacity) return;
  Serial.begin(115200);
  Serial.setTxTimeoutMs(0);
#else
  // The descriptor constructor registers CDC interface zero. USBCDC::begin()
  // would install a second RX queue that can drop the suffix of a USB packet.
  static USBCDC cdcDescriptor(0);
  USB.begin();
#endif
  std::uint64_t session{};
  esp_fill_random(&session, sizeof(session));
  if (!session) return;  // Zero belongs to the bootstrap request. Leave Wire closed.
  static Transport bus(Wire, board, profile.hz, session, profile.frames, receiveOnly);
  tmp11x_cli::formatImageDigest(esp_app_get_description()->app_elf_sha256, imageId);
  auto platform = profile.platform();
  platform.session = bus.snapshot().session;
  platform.firmware = TMP11X_SOURCE_REVISION;
  platform.build = imageId;
  platform.nowUs = [](void*) { return static_cast<std::uint32_t>(micros()); };
  platform.resolutionUs = 1;
  if (demo::beginOwnedWire(Wire, i2cIsInit(0), TMP11X_SDA, TMP11X_SCL, profile.hz)) {
    platform.counters = [](void*) { return profile.counters(bus.snapshot(), 0); };
    binding.model = TMP11x::Model::TMP117;
    binding.i2cAddress = TMP11X_ADDRESS;
    binding.i2cUser = &bus;
    platform.configureTransport = Transport::configure;
    platform.configureTransport(binding);
    binding.nowMs = [](void*) -> std::uint32_t { return millis(); };
    binding.i2cTimeoutMs = 1000;
    if (sensor.bind(binding).ok()) {
      platform.discoveryBinding = &binding;
      platform.bindMask = platform.discoverMask = profile.mask;
    }
  } else {
    // No reliable boot history or bus configuration. Leave xfer unavailable.
    platform.busHz = 0;
  }
  cli.emplace(sensor, platform);
#endif
}

void loop() {
#if TMP11X_CLI_DIRECT_PROGRAM
  // runProgram returned. Never reopen the controller or fall back to Serial.
  delay(1000);
#else
  if (!cli || !console.turn(*cli, port)) delay(1000);
#endif
}
