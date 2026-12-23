#include "Console.h"
#include "FirmwareRevision.h"
#include "IdfTransport.h"
#include "CliConsole.h"
#include "ObservationProfile.h"

#include <driver/i2c_master.h>
#include <esp_app_desc.h>
#include <esp_log.h>
#include <esp_random.h>
#include <esp_timer.h>
#include <freertos/task.h>
#if !CONFIG_VFS_SUPPORT_IO
#error "The observation console requires IDF VFS I/O at startup"
#endif
#if TMP11X_CLI_DIRECT_PROGRAM
#include "../../../esp32/S3ProgramFirmware.h"
#elif CONFIG_IDF_TARGET_ESP32S2 && CONFIG_ESP_CONSOLE_USB_CDC
#include <esp32s2/rom/usb/usb_device.h>
#include <esp_private/usb_console.h>
#elif CONFIG_IDF_TARGET_ESP32S3 && CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG
#include <driver/usb_serial_jtag.h>
#include <driver/usb_serial_jtag_select.h>
#include <driver/usb_serial_jtag_vfs.h>
#else
#error "Select ROM USB CDC on S2 or USB Serial/JTAG on S3"
#endif

#include <cstdio>

#ifndef TMP11X_SECOND_SENSOR
#define TMP11X_SECOND_SENSOR 0
#endif
#ifndef TMP11X_ADDRESS
#define TMP11X_ADDRESS 0x48
#endif
#ifndef TMP11X_SCL_HZ
#define TMP11X_SCL_HZ 100000
#endif

namespace {
namespace demo = tmp11x_idf;
using TMP11x::Status;
#if CONFIG_IDF_TARGET_ESP32S2
constexpr auto chip = demo::timing::Chip::s2;
#elif CONFIG_IDF_TARGET_ESP32S3
constexpr auto chip = demo::timing::Chip::s3;
#else
#error "Use the board-supplied P4 consumer for ESP32-P4"
#endif
constexpr std::uint32_t sclHz{TMP11X_SCL_HZ};
static_assert(demo::timing::clockSupported(chip, sclHz), "SCL outside target clock range");
static_assert(CONFIG_ESP_MAIN_TASK_AFFINITY == 0, "Install and use the bus on CPU 0");
static_assert(TMP11X_SECOND_SENSOR == 0 || TMP11X_SECOND_SENSOR == 1, "Invalid second sensor option");
// ADD0 strap: GND 0x48, V+ 0x49, SDA 0x4A, SCL 0x4B. The optional second sensor is 0x49.
static_assert(TMP11X_ADDRESS >= 0x48 && TMP11X_ADDRESS <= 0x4B, "Primary address must be 0x48-0x4B");
static_assert(!TMP11X_SECOND_SENSOR || TMP11X_ADDRESS == 0x48, "The second sensor requires primary address 0x48");
constexpr std::uint8_t addresses[] = {TMP11X_ADDRESS,
#if TMP11X_SECOND_SENSOR
    0x49,
#endif
    0x00, 0x0C
};
constexpr std::size_t deviceCount = sizeof(addresses) / sizeof(addresses[0]);
// Bind and discovery bit i selects 0x48 + i.
constexpr std::uint8_t addressMask = (1U << (TMP11X_ADDRESS - 0x48)) | (TMP11X_SECOND_SENSOR ? 2U : 0U);
constexpr tmp11x_cli::ObservationProfile profile{"IDF", CONFIG_IDF_TARGET, TMP11X_CLI_PROFILE, addressMask, sclHz};
#if TMP11X_CLI_DIRECT_PROGRAM
static_assert(profile.validProgram(), "Select the single S3 PROGRAM target at 0x4B and 100 kHz");
#else
static_assert(profile.validFrames(), "Check dedicated CLI flag and direct S3 0x4B 100 kHz profile");
#endif

struct Bus : demo::MasterTransfers {
  i2c_master_bus_handle_t bus{};
  Handle devices[deviceCount]{};
  static std::uint64_t nowUs() { return static_cast<std::uint64_t>(esp_timer_get_time()); }

  esp_err_t open() {
    // Error logging in the synchronous driver can wait on USB. Keep the
    // native error for the owner's report outside the transfer instead.
    static constexpr char masterTag[] = "i2c.master";
    esp_log_level_set(masterTag, ESP_LOG_NONE);
    if (esp_log_level_get(masterTag) != ESP_LOG_NONE) return ESP_ERR_INVALID_STATE;
    i2c_master_bus_config_t config{};
    config.i2c_port = I2C_NUM_0;
    config.sda_io_num = GPIO_NUM_8;
    config.scl_io_num = GPIO_NUM_9;
    config.clk_source = I2C_CLK_SRC_DEFAULT;
    config.glitch_ignore_cnt = 7;
    config.trans_queue_depth = 0;  // A positive depth selects async even without callbacks.
    esp_err_t result = i2c_new_master_bus(&config, &bus);
    if (result != ESP_OK) return result;
    for (std::size_t i = 0; i < deviceCount; ++i) {
      if ((addresses[i] == 0 && !profile.frames.generalCallReset) ||
          (addresses[i] == 0x0C && !profile.frames.alertResponse)) continue;
      i2c_device_config_t dev{};
      dev.dev_addr_length = I2C_ADDR_BIT_LEN_7;
      dev.device_address = addresses[i];
      dev.scl_speed_hz = sclHz;
      result = i2c_master_bus_add_device(bus, &dev, &devices[i]);
      if (result != ESP_OK) {
        for (auto handle : devices) if (handle) i2c_master_bus_rm_device(handle);
        i2c_del_master_bus(bus);
        return result;
      }
    }
    return ESP_OK;
  }

  // Direct, exclusively owned routes. Selecting a handle emits no bus traffic.
  Status select(std::uint8_t address, std::uint32_t, demo::Attempts&, Handle& handle) const {
    for (std::size_t i = 0; i < deviceCount; ++i) {
      if (address == addresses[i] && devices[i]) {
        handle = devices[i];
        return Status::Ok();
      }
    }
    return Status::Error(TMP11x::Err::INVALID_CONFIG, "Unconfigured IDF address");
  }
};

#if !TMP11X_CLI_DIRECT_PROGRAM
struct UsbPort {
#if CONFIG_ESP_CONSOLE_USB_CDC
  portMUX_TYPE txLock = portMUX_INITIALIZER_UNLOCKED;
  bool open() { return esp_usb_console_is_installed(); }
  int read(std::uint8_t* out, std::size_t len) { return esp_usb_console_read_buf(reinterpret_cast<char*>(out), len); }
  int write(const char* data, std::size_t len) {
    // S2 ROM CDC bulk IN endpoint. The IDF console ISR consumes the TX-ready
    // event. Query FIFO space directly and keep the check and copy on this
    // single core together so another console writer cannot take the space.
    constexpr std::uint8_t bulkIn = 0x84;
    std::uint32_t accepted = 0;
    portENTER_CRITICAL(&txLock);
    if (usb_write_would_block(bulkIn) == 0 &&
        usb_write(bulkIn, reinterpret_cast<const std::uint8_t*>(data), len, &accepted) != 0)
      accepted = 0;
    portEXIT_CRITICAL(&txLock);
    return static_cast<int>(accepted);
  }
#else
  bool open() {
    usb_serial_jtag_driver_config_t config{};
    config.rx_buffer_size = tmp11x_cli::usbRxCapacity;
    config.tx_buffer_size = 512;
    if (usb_serial_jtag_driver_install(&config) != ESP_OK) return false;
    usb_serial_jtag_vfs_use_driver();  // SDK output shares the driver's TX ring.
    return true;
  }
  int read(std::uint8_t* out, std::size_t len) { return usb_serial_jtag_read_bytes(out, len, 0); }
  std::size_t available() const { return usb_serial_jtag_get_read_bytes_available(); }
  int write(const char* data, std::size_t len) {
    return usb_serial_jtag_is_connected() ? usb_serial_jtag_write_bytes(data, len, 0) : 0;
  }
#endif
};
#endif

Bus backend;
using Transport = demo::Transport<Bus>;
}  // namespace

extern "C" void app_main() {
#if TMP11X_CLI_DIRECT_PROGRAM
  tmp11x_cli::runProgram(profile, TMP11X_SOURCE_REVISION,
      [](std::uint8_t address, std::uint32_t hz, std::uint64_t session, tmp11x_example::BusFrames frames) -> Transport* {
        if (address != addresses[0] || hz != sclHz || backend.open() != ESP_OK) return nullptr;
        static Transport bus(backend, chip, hz, session, frames);
        return &bus;
      });
#else
  std::uint64_t session{};
  if (!demo::startSession(session, esp_fill_random)) return;
  static Transport bus(backend, chip, profile.hz, session, profile.frames);
  UsbPort port;
  if (!port.open()) { std::fprintf(stderr, "CLI USB console unavailable\n"); return; }
  demo::Console<UsbPort, chip == demo::timing::Chip::s3> usb(port);
  static char imageId[65];
  tmp11x_cli::formatImageDigest(esp_app_get_description()->app_elf_sha256, imageId);
  auto platform = profile.platform();
  platform.session = session;
  platform.firmware = TMP11X_SOURCE_REVISION;
  platform.build = imageId;
  // The timer task only wakes the serial owner. All CONFIG reads remain in
  // app_main. A tick-only wait would quantize a 1 ms trace to the RTOS tick.
  esp_timer_create_args_t wakeArgs{};
  wakeArgs.name = "trace-wake";
  wakeArgs.arg = xTaskGetCurrentTaskHandle();
  wakeArgs.callback = [](void* owner) { xTaskNotifyGive(static_cast<TaskHandle_t>(owner)); };
  esp_timer_handle_t wake{};
  if (esp_timer_create(&wakeArgs, &wake) == ESP_OK) {
    platform.nowUs = [](void*) { return static_cast<std::uint32_t>(esp_timer_get_time()); };
    platform.resolutionUs = 1;
  }
  platform.counters = [](void*) {
    const auto c = bus.snapshot();
    return profile.counters(c, c.muxWrites);
  };
  static TMP11x::TMP11x sensor;
  static TMP11x::Config binding;
  if (backend.open() == ESP_OK) {
    binding.model = TMP11x::Model::TMP117;
    binding.i2cAddress = addresses[0];
    binding.i2cTimeoutMs = 1000;
    binding.i2cUser = &bus;
    platform.configureTransport = Transport::configure;
    platform.configureTransport(binding);
    binding.nowMs = [](void*) { return static_cast<std::uint32_t>(Bus::nowUs() / 1000); };
    if (sensor.bind(binding).ok()) {
      platform.discoveryBinding = &binding;
      platform.bindMask = platform.discoverMask = profile.mask;
    }
  }
  static tmp11x_cli::Cli cli(sensor, platform);
  tmp11x_cli::CliConsole console;
  // The S3 has a 512-byte TX ring. Pacing every 64-byte packet by a
  // tick leaves too few CONFIG polls to bracket single conversions.
  constexpr unsigned packets = chip == demo::timing::Chip::s3 ? 4 : 1;
  while (console.turn<packets>(cli, usb)) {
    const auto wait = cli.traceWaitUs();
    if (!wait) vTaskDelay(1);
    else if (*wait) {
      const auto delayUs = std::min<std::uint32_t>(*wait, portTICK_PERIOD_MS * 1000u);
      if (esp_timer_start_once(wake, delayUs) == ESP_OK) ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
      else vTaskDelay(1);
    }
  }
  if (wake) esp_timer_delete(wake);
#endif
}
