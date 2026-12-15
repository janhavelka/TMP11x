#pragma once

#include "esp_partition.h"
#include <string>

struct usb_serial_jtag_driver_config_t {
  std::uint32_t tx_buffer_size, rx_buffer_size;
};

namespace usb_double {
struct Link {
  usb_serial_jtag_driver_config_t config{};
  bool connected{true}, installed{}, installFailure{}, disconnectedOnRead{}, resetOnWrite{}, lossDuringFlash{};
  std::uint32_t enabled{}, raw{};
  int readLimit{64}, writeLimit{64}, txStatus{};
  std::string in, out;
};
inline Link link;
}  // namespace usb_double

bool usb_serial_jtag_is_driver_installed();
bool usb_serial_jtag_is_connected();
int usb_serial_jtag_driver_install(usb_serial_jtag_driver_config_t*);
constexpr int ESP_ERR_TIMEOUT = 0x107;
int usb_serial_jtag_wait_tx_done(unsigned);
int usb_serial_jtag_read_bytes(void*, std::uint32_t, unsigned);
int usb_serial_jtag_write_bytes(const void*, std::size_t, unsigned);
