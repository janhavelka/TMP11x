#include "Board.h"
#include "Consumer.h"
#include "FirmwareRevision.h"
#include <driver/gpio.h>
#include <driver/i2c_master.h>
#include <esp_log.h>
#include <esp_random.h>
#include <esp_timer.h>
#include <freertos/task.h>
#include <soc/soc_caps.h>

#include <cinttypes>
#include <cstdio>

#if !CONFIG_IDF_TARGET_ESP32P4 || CONFIG_FREERTOS_SMP || CONFIG_PM_ENABLE
#error "This example requires ESP32-P4, the IDF kernel and fixed clocks"
#endif
static_assert(CONFIG_ESP_MAIN_TASK_AFFINITY == 0 && CONFIG_FREERTOS_HZ == 1000 &&
              CONFIG_XTAL_FREQ == 40, "Reaudit P4 IRQ affinity, ticks and HP I2C clock");

namespace {
using p4::board;
using TMP11x::Status;

bool validPins() {
  return board.port >= 0 && static_cast<unsigned>(board.port) < SOC_HP_I2C_NUM &&
         board.sda != board.scl && GPIO_IS_VALID_OUTPUT_GPIO(board.sda) &&
         GPIO_IS_VALID_OUTPUT_GPIO(board.scl);
}

constexpr tmp11x_example::BusFrames enabledFrames{};

class Hardware : public tmp11x_idf::MasterTransfers {
 public:
  static std::uint64_t nowUs() { return static_cast<std::uint64_t>(esp_timer_get_time()); }

  esp_err_t open() {
    // Error reporting is done after the bounded transfer returns.
    esp_log_level_set("i2c.master", ESP_LOG_NONE);
    if (esp_log_level_get("i2c.master") != ESP_LOG_NONE) return ESP_ERR_INVALID_STATE;

    i2c_master_bus_config_t config{};
    config.i2c_port = static_cast<i2c_port_num_t>(board.port);
    config.sda_io_num = static_cast<gpio_num_t>(board.sda);
    config.scl_io_num = static_cast<gpio_num_t>(board.scl);
    config.clk_source = I2C_CLK_SRC_XTAL;
    config.glitch_ignore_cnt = 7;
    // Queue depth zero, no asynchronous callbacks, external pullups.
    esp_err_t result = i2c_new_master_bus(&config, &bus_);
    if (result != ESP_OK) return result;
    result = add(board.first.address, first_);
    if (result == ESP_OK && board.second.address && board.second.address != board.first.address)
      result = add(board.second.address, second_);
    if (result == ESP_OK && enabledFrames.generalCallReset) result = add(0, reset_);
    if (result == ESP_OK && enabledFrames.alertResponse) result = add(0x0C, alert_);
    if (result == ESP_OK && board.muxAddress >= 0)
      result = add(static_cast<std::uint8_t>(board.muxAddress), mux_);
    if (result != ESP_OK) {
      if (alert_) i2c_master_bus_rm_device(alert_);
      if (reset_) i2c_master_bus_rm_device(reset_);
      if (second_) i2c_master_bus_rm_device(second_);
      if (first_) i2c_master_bus_rm_device(first_);
      i2c_del_master_bus(bus_);
    }
    return result;
  }

  Handle device(std::uint8_t address) const {
    if (address == 0) return reset_;
    if (address == 0x0C) return alert_;
    if (address == board.first.address) return first_;
    return address == board.second.address ? second_ : nullptr;
  }

  Status selectMask(const std::uint8_t* persistentByte, int ms) const {
    return tmp11x_idf::sdkStatus(i2c_master_transmit(mux_, persistentByte, 1, ms), ESP_ERR_TIMEOUT);
  }

 private:
  esp_err_t add(std::uint8_t address, Handle& handle) {
    i2c_device_config_t dev{};
    dev.dev_addr_length = I2C_ADDR_BIT_LEN_7;
    dev.device_address = address;
    dev.scl_speed_hz = tmp11x_shared::SharedBus<Hardware>::clockHz;
    return i2c_master_bus_add_device(bus_, &dev, &handle);
  }
  i2c_master_bus_handle_t bus_{};
  Handle first_{}, second_{}, mux_{}, reset_{}, alert_{};
};
}  // namespace

extern "C" void app_main() {
  std::printf("TMP11x P4 shared bus source=%s min_rev=%d\n", TMP11X_SOURCE_REVISION,
              CONFIG_ESP32P4_REV_MIN_FULL);
  const bool single = !TMP11X_WITH_TMP1X2 && board.second.address == 0 && board.second.channel == -1;
  if (!validPins() ||
      !tmp11x_shared::validTopology(board.first, single ? nullptr : &board.second, board.muxAddress)) {
    std::puts("Configure the P4 port, SDA/SCL, sensor addresses and their routes in menuconfig.");
    return;
  }
  // The main task installs the IRQ on CPU0 and serializes all route and sensor
  // operations. Handles and SDK staging remain alive through any late interrupt.
  std::uint64_t session{};
  if (!tmp11x_idf::startSession(session, esp_fill_random)) return;
  static Hardware hardware;
  const auto opened = hardware.open();
  if (opened != ESP_OK) {
    std::printf("I2C setup failed: %s (%d)\n", esp_err_to_name(opened), int(opened));
    return;
  }
  static tmp11x_shared::SharedBus<Hardware> bus(hardware, board.muxAddress, session, enabledFrames);
  static tmp11x_shared::Consumer<Hardware> consumer(bus, board.first, board.second);
  if (consumer.bind() && consumer.start()) {
    while (!consumer.done()) {
      consumer.poll();
      vTaskDelay(1);
    }
  } else {
    std::puts("Shared-bus binding or job admission failed.");
  }
  for (unsigned i = 0; i < consumer.deviceCount(); ++i) {
    const auto& result = consumer.receipt(i);
    const auto endpoint = i == 0 ? board.first : board.second;
    std::printf("addr=0x%02X channel=%d status=%s detail=%" PRId32,
                unsigned(endpoint.address), endpoint.channel, result.status, result.detail);
    std::printf(" write_possible=%u", unsigned(result.writePossible));
    if (result.hasSample)
      std::printf(" temperature_C=%.4f observed_ms=%" PRIu32 " timestamp_valid=%u fresh=%u",
                  result.celsius, result.observedAtMs, unsigned(result.timestampValid),
                  unsigned(result.freshConversion));
    std::putchar('\n');
  }
  const auto counts = bus.snapshot();
  std::printf("boot=%016" PRIx64 " attempts pointer=%" PRIu32 " data_write=%" PRIu32
              " read=%" PRIu32 " mux=%" PRIu32 " saturated=%u\n",
              counts.session, counts.pointerWrites, counts.dataWrites, counts.reads,
              counts.muxWrites, unsigned(counts.saturated));
}
