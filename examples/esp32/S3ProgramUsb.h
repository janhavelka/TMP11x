#pragma once

#include "Tmp11xCli.h"
#include <driver/usb_serial_jtag.h>
#include <driver/usb_serial_jtag_select.h>
#include <hal/usb_serial_jtag_ll.h>

#if !CONFIG_IDF_TARGET_ESP32S3 || !TMP11X_CLI_DIRECT_PROGRAM
#error "Only the S3 PROGRAM console owns this USB Serial/JTAG port"
#endif

namespace tmp11x_cli {

/// Exclusive S3 USB Serial/JTAG transport for both SDKs. Disable HWCDC,
/// ROM output and other console users first. Keep the driver for the whole
/// boot. Only one LF-terminated owner request may be outstanding.
class S3ProgramUsb {
 public:
  S3ProgramUsb() = default;
  S3ProgramUsb(const S3ProgramUsb&) = delete;
  S3ProgramUsb& operator=(const S3ProgramUsb&) = delete;

  /// Call once after USB enumeration. Start a new reset observation interval
  /// before installing the sole ISR. Never clear a reset during the session.
  bool open() {
    if (attempted_) return false;
    attempted_ = true;
    if (usb_serial_jtag_is_driver_installed() || usb_serial_jtag_ll_get_intr_ena_status() ||
        !usb_serial_jtag_is_connected()) return false;
    usb_serial_jtag_ll_clr_intsts_mask(USB_SERIAL_JTAG_INTR_BUS_RESET);
    usb_serial_jtag_driver_config_t config{};
    config.rx_buffer_size = 512;  // Byte ring, with room for a full request even before the first read.
    config.tx_buffer_size = 512;
    if (usb_serial_jtag_driver_install(&config) != ESP_OK) return false;
    live_ = true;
    return readyForOutput();
  }

  /// Recheck after slow flash operations and before servicing pending output.
  /// A new request before the previous reply is a stream error.
  bool readyForOutput() {
    live_ = healthy() && !received_ && !usb_serial_jtag_get_read_bytes_available();
    return live_;
  }

  std::size_t readBytes(std::uint8_t* out, std::size_t size) {
    if (!healthy() || !out || !size || size > 64 ||
        usb_serial_jtag_get_read_bytes_available() > limit - received_) return fail();
    // A successful write only queues bytes. Do not feed even a prefix
    // while the preceding challenge or reply is still in flight.
    if (!txIdle()) return live_ ? 0 : SIZE_MAX;
    const int n = usb_serial_jtag_read_bytes(out, size, 0);
    if (n < 0 || static_cast<std::size_t>(n) > size || !healthy()) return fail();
    for (int i = 0; i < n; ++i) {
      if (out[i] == '\n') {
        if (i + 1 != n || usb_serial_jtag_get_read_bytes_available()) return fail();
        received_ = 0;
      } else if (out[i] < 32 || out[i] > 126 || ++received_ >= limit) return fail();
    }
    return static_cast<std::size_t>(n);
  }

  std::size_t writeBytes(const char* data, std::size_t size) {
    if (!readyForOutput() || !data || !size || size > 64) return fail();
    // IDF takes the idle semaphore before enqueueing. An earlier packet's
    // completion ISR could give it back in between. Keep only one in flight.
    if (!txIdle()) return live_ ? 0 : SIZE_MAX;
    const int n = usb_serial_jtag_write_bytes(data, size, 0);
    if (n < 0 || static_cast<std::size_t>(n) > size || !healthy()) return fail();
    return static_cast<std::size_t>(n);
  }

 private:
  bool txIdle() {
    const auto tx = usb_serial_jtag_wait_tx_done(0);
    if (tx == ESP_OK) return true;
    live_ = tx == ESP_ERR_TIMEOUT && healthy() && !usb_serial_jtag_get_read_bytes_available();
    return false;
  }

  bool healthy() const {
    // IDF's ISR clears only RX and TX events. The connection monitor samples
    // SOF. The sticky raw bus reset also catches re-enumeration between turns.
    return live_ && usb_serial_jtag_is_driver_installed() && usb_serial_jtag_is_connected() &&
           !(usb_serial_jtag_ll_get_intraw_mask() & USB_SERIAL_JTAG_INTR_BUS_RESET);
  }
  std::size_t fail() {
    live_ = false;
    return SIZE_MAX;
  }
  static constexpr std::size_t limit = 257;
  std::size_t received_{};
  bool attempted_{}, live_{};
};

}  // namespace tmp11x_cli
