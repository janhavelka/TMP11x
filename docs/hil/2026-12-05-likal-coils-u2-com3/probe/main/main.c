// TMP11x stage 40 bench probe for the Likal_coils head on COM3.
// Bus-silent until a host line command. Each command runs at most once per boot:
//   hello  passive banner, no I2C
//   id     DEVICE_ID: pointer byte 0x0F then a two-byte read at 0x4B (no data write)
//   scan   address-only write probe (START, address+W, STOP) of 0x08..0x77 at 100 kHz
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include "driver/i2c_master.h"
#include "driver/usb_serial_jtag.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define PROBE_SDA 8
#define PROBE_SCL 9
#define PROBE_HZ 100000
#define PROBE_TARGET 0x4B

static i2c_master_bus_handle_t bus;
static esp_err_t bus_status = ESP_FAIL;
static bool id_done, scan_done;

static void out(const char *text) {
  usb_serial_jtag_write_bytes(text, strlen(text), pdMS_TO_TICKS(200));
}

static void open_bus(void) {
  if (bus_status == ESP_OK) return;
  i2c_master_bus_config_t config = {0};
  config.i2c_port = I2C_NUM_0;
  config.sda_io_num = PROBE_SDA;
  config.scl_io_num = PROBE_SCL;
  config.clk_source = I2C_CLK_SRC_DEFAULT;
  config.glitch_ignore_cnt = 7;
  config.trans_queue_depth = 0;
  bus_status = i2c_new_master_bus(&config, &bus);
}

static void do_id(void) {
  char line[160];
  if (id_done) { out("P40 id refused=already_run\n"); return; }
  id_done = true;
  open_bus();
  if (bus_status != ESP_OK) {
    snprintf(line, sizeof line, "P40 id bus_err=%s\n", esp_err_to_name(bus_status));
    out(line);
    return;
  }
  i2c_device_config_t dev_config = {0};
  dev_config.dev_addr_length = I2C_ADDR_BIT_LEN_7;
  dev_config.device_address = PROBE_TARGET;
  dev_config.scl_speed_hz = PROBE_HZ;
  i2c_master_dev_handle_t dev;
  esp_err_t err = i2c_master_bus_add_device(bus, &dev_config, &dev);
  uint8_t pointer = 0x0F, word[2] = {0, 0};
  if (err == ESP_OK) {
    err = i2c_master_transmit_receive(dev, &pointer, 1, word, 2, 50);
    i2c_master_bus_rm_device(dev);
  }
  if (err == ESP_OK)
    snprintf(line, sizeof line, "P40 id addr=0x%02x ptr=0x%02x err=ESP_OK raw=0x%02x%02x\n",
             PROBE_TARGET, pointer, word[0], word[1]);
  else
    snprintf(line, sizeof line, "P40 id addr=0x%02x ptr=0x%02x err=%s raw=null\n",
             PROBE_TARGET, pointer, esp_err_to_name(err));
  out(line);
}

static void do_scan(void) {
  char line[720];
  if (scan_done) { out("P40 scan refused=already_run\n"); return; }
  scan_done = true;
  open_bus();
  if (bus_status != ESP_OK) {
    snprintf(line, sizeof line, "P40 scan bus_err=%s\n", esp_err_to_name(bus_status));
    out(line);
    return;
  }
  char acks[256] = "", others[320] = "";
  int ack_count = 0, nack_count = 0, other_count = 0;
  for (uint16_t addr = 0x08; addr <= 0x77; ++addr) {
    esp_err_t err = i2c_master_probe(bus, addr, 20);
    char item[48];
    if (err == ESP_OK) {
      snprintf(item, sizeof item, "%s0x%02x", ack_count ? "," : "", addr);
      strncat(acks, item, sizeof acks - strlen(acks) - 1);
      ++ack_count;
    } else if (err == ESP_ERR_NOT_FOUND) {
      ++nack_count;
    } else {
      snprintf(item, sizeof item, "%s0x%02x:%s", other_count ? "," : "", addr, esp_err_to_name(err));
      strncat(others, item, sizeof others - strlen(others) - 1);
      ++other_count;
    }
  }
  snprintf(line, sizeof line, "P40 scan range=0x08-0x77 hz=100000 acks=%d ack=%s nacks=%d errors=%d err=%s\n",
           ack_count, ack_count ? acks : "none", nack_count, other_count, other_count ? others : "none");
  out(line);
}

void app_main(void) {
  esp_log_level_set("*", ESP_LOG_NONE);
  usb_serial_jtag_driver_config_t usb = {.rx_buffer_size = 256, .tx_buffer_size = 1024};
  if (usb_serial_jtag_driver_install(&usb) != ESP_OK) return;
  char buffer[64];
  size_t used = 0;
  for (;;) {
    uint8_t byte;
    if (usb_serial_jtag_read_bytes(&byte, 1, pdMS_TO_TICKS(50)) != 1) continue;
    if (byte == '\r' || byte == '\n') {
      buffer[used] = '\0';
      if (!strcmp(buffer, "hello"))
        out("P40 probe ready sda=8 scl=9 hz=100000 target=0x4b bus_silent_until_command=1\n");
      else if (!strcmp(buffer, "id")) do_id();
      else if (!strcmp(buffer, "scan")) do_scan();
      else if (used) out("P40 unknown\n");
      used = 0;
    } else if (used < sizeof buffer - 1) {
      buffer[used++] = (char)byte;
    }
  }
}
