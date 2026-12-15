#pragma once

#include "S3ProgramConsole.h"
#include "S3ProgramUsb.h"
#include <esp_app_desc.h>
#include <esp_random.h>
#include <esp_rom_sys.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

extern "C" bool g_usb_print;

namespace tmp11x_cli {

/// One call from setup or app_main. Keep the port and history for the
/// lifetime of this boot. Every return is terminal, including USB loss.
template<class Open>
void runProgram(const ObservationProfile& profile, const char* revision, Open open) {
  static S3ProgramUsb port;
  if (!profile.validProgram()) return;
  esp_rom_install_channel_putc(2, nullptr);
  g_usb_print = false;
  // Allow the host to enumerate and the IDF SOF monitor to sample the link.
  // The host must already own the reader when the challenge is sent.
  vTaskDelay(pdMS_TO_TICKS(2000));
  if (!port.open()) return;

  static char imageId[65];
  formatImageDigest(esp_app_get_description()->app_elf_sha256, imageId);
  auto metadata = profile.platform();
  metadata.firmware = revision;
  metadata.build = imageId;
  metadata.nowUs = [](void*) { return static_cast<std::uint32_t>(esp_timer_get_time()); };
  metadata.resolutionUs = 1;
  std::uint64_t nonce{};
  esp_fill_random(&nonce, sizeof(nonce));
  if (!nonce) return;
  static S3ProgramConsole owner(metadata, [](void*) {
    return static_cast<std::uint32_t>(esp_timer_get_time() / 1000);
  }, nonce);
  for (;;) {
    const auto state = owner.start(port, open);
    if (state == S3ProgramConsole::State::FAILED) return;
    if (state == S3ProgramConsole::State::ADMITTED) break;
    vTaskDelay(1);
  }
  while (owner.turn(port)) {
    const auto wait = owner.traceWaitUs();
    if (!wait || *wait >= 1000) vTaskDelay(1);
  }
}

}  // namespace tmp11x_cli
