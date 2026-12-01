#include "Consumer.h"
#include "HostChannels.h"

#include <cstdio>

int run(bool paired) {
  using tmp11x_shared::HostChannels;
  using tmp11x_shared::Endpoint;
  HostChannels hw;
  const Endpoint first{0x48, paired ? 0 : -1};
  const Endpoint second = paired ? Endpoint{0x48, 1} : Endpoint{0, -1};
  if (!paired) hw.mask = 1;  // A single, directly wired sensor in this host scenario.
  tmp11x_shared::SharedBus<HostChannels> bus(hw, paired ? 0x70 : -1, 1);
  tmp11x_shared::Consumer<HostChannels> app(bus, first, second);
  if (!app.bind() || !app.start()) return 1;
  for (unsigned turn = 0; turn < 12000 && !app.done(); ++turn) {
    app.poll();
    hw.clockUs += 1000;
  }
  bool valid = app.ok() && app.deviceCount() == (paired ? 2U : 1U);
  for (unsigned i = 0; i < app.deviceCount(); ++i) {
    const auto& reading = app.receipt(i);
    std::printf("channel=%d status=%s detail=%ld celsius=%.3f owner_ms=%lu fresh=%d\n",
                i == 0 ? first.channel : second.channel, reading.status, static_cast<long>(reading.detail), reading.celsius,
                static_cast<unsigned long>(reading.observedAtMs), int(reading.freshConversion));
    valid = valid && reading.hasSample && reading.timestampValid && reading.freshConversion &&
            reading.celsius == (i == 0 ? 25.0 : -1.0) && hw.channels[i].shots == 1;
  }
  valid = valid && (paired ? bus.snapshot().muxWrites > 1 : bus.snapshot().muxWrites == 0);
  return valid ? 0 : 1;
}

int main() {
#if !TMP11X_WITH_TMP1X2
  if (run(false)) return 1;
#endif
  return run(true);
}
