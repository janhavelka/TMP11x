#include "Console.h"
#include "FirmwareRevision.h"
#include "IdfTransport.h"
#include "Observation.h"
#include <TMP11x/Version.h>

#include <driver/i2c_master.h>
#include <esp_app_desc.h>
#include <esp_log.h>
#include <esp_random.h>
#include <esp_timer.h>
#include <freertos/task.h>
#if !CONFIG_VFS_SUPPORT_IO
#error "The observation console requires IDF VFS I/O at startup"
#endif
#if CONFIG_IDF_TARGET_ESP32S2 && CONFIG_ESP_CONSOLE_USB_CDC
#include <esp32s2/rom/usb/usb_device.h>
#include <esp_private/usb_console.h>
#elif CONFIG_IDF_TARGET_ESP32S3 && CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG
#include <driver/usb_serial_jtag.h>
#include <driver/usb_serial_jtag_vfs.h>
#else
#error "Select ROM USB CDC on S2 or USB Serial/JTAG on S3"
#endif

#include <cinttypes>
#include <cstdarg>
#include <cstdio>

#ifndef TMP11X_SECOND_SENSOR
#define TMP11X_SECOND_SENSOR 0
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
constexpr std::uint32_t sclHz = TMP11X_SCL_HZ;
static_assert(demo::timing::clockSupported(chip, sclHz), "SCL outside target clock range");
static_assert(CONFIG_ESP_MAIN_TASK_AFFINITY == 0, "Install and use the bus on CPU 0");
static_assert(TMP11X_SECOND_SENSOR == 0 || TMP11X_SECOND_SENSOR == 1, "Invalid second sensor option");
constexpr std::uint8_t addresses[] = {0x48
#if TMP11X_SECOND_SENSOR
    , 0x49
#endif
};
constexpr std::size_t deviceCount = sizeof(addresses) / sizeof(addresses[0]);

struct Bus {
  using Handle = i2c_master_dev_handle_t;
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
      i2c_device_config_t dev{};
      dev.dev_addr_length = I2C_ADDR_BIT_LEN_7;
      dev.device_address = addresses[i];
      dev.scl_speed_hz = sclHz;
      result = i2c_master_bus_add_device(bus, &dev, &devices[i]);
      if (result != ESP_OK) {
        while (i > 0) i2c_master_bus_rm_device(devices[--i]);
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
  Status read(Handle dev, const std::uint8_t* pointer, std::uint8_t* word, int ms) const {
    return demo::sdkStatus(i2c_master_transmit_receive(dev, pointer, 1, word, 2, ms), ESP_ERR_TIMEOUT);
  }
  Status write(Handle dev, const std::uint8_t* frame, int ms) const {
    return demo::sdkStatus(i2c_master_transmit(dev, frame, 3, ms), ESP_ERR_TIMEOUT);
  }
};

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
    config.rx_buffer_size = 256;
    config.tx_buffer_size = 512;
    if (usb_serial_jtag_driver_install(&config) != ESP_OK) return false;
    usb_serial_jtag_vfs_use_driver();  // SDK output shares the driver's TX ring.
    return true;
  }
  int read(std::uint8_t* out, std::size_t len) { return usb_serial_jtag_read_bytes(out, len, 0); }
  int write(const char* data, std::size_t len) {
    return usb_serial_jtag_is_connected() ? usb_serial_jtag_write_bytes(data, len, 0) : 0;
  }
#endif
};

Bus backend;
demo::Observation sensors[deviceCount];
using Transport = demo::Transport<Bus>;

// Persist the boot report until the endpoint accepts each byte.
struct Output {
  char bytes[1536]{};
  std::size_t size{}, sent{};
  __attribute__((format(printf, 2, 3))) void append(const char* format, ...) {
    const auto room = sizeof(bytes) - size;
    va_list args;
    va_start(args, format);
    const int n = std::vsnprintf(bytes + size, room, format, args);
    va_end(args);
    if (n >= 0 && static_cast<std::size_t>(n) < room) size += static_cast<std::size_t>(n);
    else {
      constexpr char message[] = "Observation output overflow\n";
      std::memcpy(bytes, message, sizeof(message));
      size = sizeof(message) - 1;
      sent = 0;
    }
  }
} output;

void report(std::size_t i) {
  const auto& obs = sensors[i];
  constexpr const char* steps[] = {"bind", "ID", "CONFIG", "TEMP"};
  output.append("BOM=TMP117 addr=0x%02X step=%s status=%s detail=%" PRId32, unsigned(addresses[i]),
                steps[static_cast<unsigned>(obs.step)], TMP11x::errorName(obs.status.code), obs.status.detail);
  if (obs.identity.rawValid) output.append(" ID=0x%04X compatible=%u", unsigned(obs.identity.raw), unsigned(obs.identity.compatible));
  if (obs.config) output.append(" CONFIG=0x%04X clear_mask=0x%04X", unsigned(obs.config->raw), unsigned(obs.config->readClearMask));
  if (obs.temperature) output.append(" TEMP_counts=%d fresh=unknown clear_mask=0x%04X",
                                     int(*obs.temperature->signedCounts()), unsigned(obs.temperature->readClearMask));
  if (!obs.status.ok() && (obs.step == demo::Observation::Step::config || obs.step == demo::Observation::Step::temperature))
    output.append(" flags_may_have_been_acknowledged");
  output.append("\n");
}
}  // namespace

extern "C" void app_main() {
  std::uint64_t session;
  esp_fill_random(&session, sizeof(session));
  static Transport bus(backend, chip, sclHz, session);
  UsbPort port;
  if (!port.open()) { std::fprintf(stderr, "Observation USB console unavailable\n"); return; }
  demo::Console<UsbPort> console(port);
  const auto* app = esp_app_get_description();
  output.append("Observation source=%s target=%s sdk=%s boot=%016" PRIx64 " library=%s elf=",
                TMP11X_SOURCE_REVISION, CONFIG_IDF_TARGET, app->idf_ver, session, TMP11x::version());
  for (auto byte : app->app_elf_sha256) output.append("%02x", unsigned(byte));
  output.append("\n");

  const auto opened = backend.open();
  std::size_t next = 0;
  if (opened == ESP_OK) {
    for (std::size_t i = 0; i < deviceCount; ++i) {
      TMP11x::Config config{};
      config.model = TMP11x::Model::TMP117;
      config.i2cAddress = addresses[i];
      config.i2cTimeoutMs = 1000;
      config.i2cWrite = Transport::write;
      config.i2cWriteRead = Transport::writeRead;
      config.i2cUser = &bus;
      config.nowMs = [](void*) { return static_cast<std::uint32_t>(Bus::nowUs() / 1000); };
      sensors[i].bind(config);
    }
  } else {
    output.append("IDF bus setup failed: %s (%d)\n", esp_err_to_name(opened), int(opened));
    next = deviceCount;
  }

  bool countsReported = false;
  for (;;) {
    if (next < deviceCount) {
      sensors[next].poll();
      if (sensors[next].done) report(next++);
    } else if (!countsReported) {
      const auto counts = bus.snapshot();
      output.append("Attempts pointer=%" PRIu32 " data_write=%" PRIu32 " read=%" PRIu32
                    " mux=%" PRIu32 " saturated=%u\n", counts.pointerWrites, counts.dataWrites,
                    counts.reads, counts.muxWrites, unsigned(counts.saturated));
      countsReported = true;
    }
    output.sent += console.writeBytes(output.bytes + output.sent, output.size - output.sent);
    vTaskDelay(1);
  }
}
