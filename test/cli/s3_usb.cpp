#include "Harness.h"
#include "esp/PartitionDouble.h"
#include "S3ProgramUsb.h"

namespace {
auto& usb = usb_double::link;
}

bool usb_serial_jtag_is_driver_installed() { return usb.installed; }
bool usb_serial_jtag_is_connected() {
  return usb.connected && !(usb.lossDuringFlash && partition_double::permitWrites);
}
std::uint32_t usb_serial_jtag_ll_get_intr_ena_status() { return usb.enabled; }
std::uint32_t usb_serial_jtag_ll_get_intraw_mask() { return usb.raw; }
void usb_serial_jtag_ll_clr_intsts_mask(std::uint32_t mask) {
  CHECK(!usb.installed && mask == USB_SERIAL_JTAG_INTR_BUS_RESET);
  usb.raw &= ~mask;
}
int usb_serial_jtag_driver_install(usb_serial_jtag_driver_config_t* config) {
  CHECK(!usb.installed);
  usb.config = *config;
  usb.installed = !usb.installFailure;
  return usb.installed ? ESP_OK : -1;
}
std::size_t usb_serial_jtag_get_read_bytes_available() { return usb.in.size(); }
int usb_serial_jtag_wait_tx_done(unsigned wait) {
  CHECK(usb.installed && !wait);
  return usb.txStatus;
}
int usb_serial_jtag_read_bytes(void* data, std::uint32_t size, unsigned wait) {
  CHECK(usb.installed && size && size <= 64 && !wait);
  if (usb.disconnectedOnRead) usb.connected = false;
  if (usb.readLimit < 0 || usb.readLimit > 64) return usb.readLimit;
  const auto n = std::min<std::size_t>(size, usb.readLimit);
  const auto count = usb.in.copy(static_cast<char*>(data), n);
  usb.in.erase(0, count);
  return static_cast<int>(count);
}
int usb_serial_jtag_write_bytes(const void* data, std::size_t size, unsigned wait) {
  CHECK(usb.installed && size && size <= 64 && !wait);
  if (usb.resetOnWrite) usb.raw |= USB_SERIAL_JTAG_INTR_BUS_RESET;
  if (usb.writeLimit < 0 || usb.writeLimit > 64) return usb.writeLimit;
  const auto count = std::min<std::size_t>(size, usb.writeLimit);
  usb.out.append(static_cast<const char*>(data), count);
  return static_cast<int>(count);
}

namespace {
using namespace tmp11x_cli;

void capacity() {
  for (int fault = 0; fault <= 4; ++fault) {
    usb = {};
    if (fault == 0) usb.installed = true;
    if (fault == 1) usb.enabled = 1;
    if (fault == 2) usb.connected = false;
    if (fault == 3) usb.installFailure = true;
    if (fault == 4) usb.in = "stale";
    S3ProgramUsb port;
    CHECK(!port.open());
    usb = {};
    CHECK(!port.open() && port.writeBytes("B", 1) == SIZE_MAX);
  }
  for (int chunk : {1, 7, 63, 64}) {
    usb = {};
    usb.raw = USB_SERIAL_JTAG_INTR_BUS_RESET;
    S3ProgramUsb port;
    CHECK(port.open() && !usb.raw && usb.config.rx_buffer_size >= 257 && usb.config.tx_buffer_size >= 64);
    const auto full = std::string(256, 'x') + "\n";
    CHECK(port.writeBytes("B2", 2) == 2);
    usb.out.clear();
    std::uint8_t data[64]{};
    usb.txStatus = ESP_ERR_TIMEOUT;
    CHECK(port.readBytes(data, 64) == 0);
    usb.txStatus = ESP_OK;
    usb.in = full;
    usb.readLimit = chunk;
    std::string received;
    while (!usb.in.empty()) {
      const auto n = port.readBytes(data, 64);
      CHECK(n && n <= 64);
      received.append(reinterpret_cast<const char*>(data), n);
    }
    CHECK(received == full && port.readBytes(data, 64) == 0);
    usb.writeLimit = 0;
    CHECK(port.writeBytes("reply", 5) == 0);
    usb.writeLimit = 2;
    CHECK(port.writeBytes("reply", 5) == 2 && usb.out == "re");
  }
}

void loss() {
  for (int result : {ESP_ERR_TIMEOUT, -1}) {
    usb = {};
    S3ProgramUsb port;
    CHECK(port.open() && port.writeBytes("R2", 2) == 2);
    usb.txStatus = result;
    if (result == ESP_ERR_TIMEOUT) usb.in = "Q2";
    std::uint8_t data[64]{};
    CHECK(port.readBytes(data, 64) == SIZE_MAX);
    usb.txStatus = ESP_OK;
    CHECK(port.readBytes(data, 64) == SIZE_MAX);
  }
  for (int fault = 0; fault <= 14; ++fault) {
    usb = {};
    S3ProgramUsb port;
    std::uint8_t data[64]{};
    CHECK(port.open());
    if (fault < 11) {
      usb.in = "Q2 ";
      CHECK(port.readBytes(data, 64) == 3);
      usb.in = "37 1 identity\n";
      switch (fault) {
        case 0: usb.connected = false; break;
        case 1: usb.raw = USB_SERIAL_JTAG_INTR_BUS_RESET; break;
        case 2: usb.installed = false; break;
        case 3: usb.disconnectedOnRead = true; break;
        case 4: usb.readLimit = -1; break;
        case 5: usb.readLimit = 65; break;
        case 6: usb.in += "Q"; break;
        case 7: usb.in = std::string(63, 'x') + "\nQ"; break;
        case 8: usb.in = std::string(255, 'x'); break;
        case 9: usb.in = std::string(usb.config.rx_buffer_size, 'x'); break;
        case 10: usb.in = "37 1 identity\r"; break;
      }
      CHECK(port.readBytes(data, 64) == SIZE_MAX);
    } else {
      if (fault == 11) usb.resetOnWrite = true;
      if (fault == 12) usb.writeLimit = -1;
      if (fault == 13) usb.writeLimit = 65;
      if (fault == 14) usb.in = "unexpected";
      CHECK(port.writeBytes("reply", 5) == SIZE_MAX);
    }
    usb = {};
    usb.installed = true;
    CHECK(!port.readyForOutput() && !port.open() && port.readBytes(data, 64) == SIZE_MAX);
    CHECK(port.writeBytes("reply", 5) == SIZE_MAX && usb.out.empty());
  }
}

void transmitOneAtATime() {
  for (int fault = 0; fault <= 2; ++fault) {
    usb = {};
    S3ProgramUsb port;
    const std::string first(64, 'R');
    CHECK(port.open() && port.writeBytes(first.data(), first.size()) == first.size());
    usb.txStatus = fault == 1 ? -1 : ESP_ERR_TIMEOUT;
    if (fault == 2) usb.in = "Q2";
    CHECK(port.writeBytes("end\n", 4) == (fault ? SIZE_MAX : 0));
    CHECK(usb.out == first);
    usb.txStatus = ESP_OK;
    usb.in.clear();
    CHECK(port.writeBytes("end\n", 4) == (fault ? SIZE_MAX : 4));
    CHECK(usb.out == (fault ? first : first + "end\n"));
  }
}
}  // namespace

void checkS3Usb() {
  capacity();
  loss();
  transmitOneAtATime();
}
