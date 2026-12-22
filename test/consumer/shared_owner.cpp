#include "HostChannels.h"
#include "SharedBus.h"

#include <TMP11x/CommandTable.h>
#include <TMP11x/TMP11x.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>

static void check(bool ok, const char* expression, int line) {
  if (!ok) {
    std::fprintf(stderr, "shared_owner.cpp:%d failed %s\n", line, expression);
    std::exit(EXIT_FAILURE);
  }
}
#define CHECK(expression) check((expression), #expression, __LINE__)

int main() {
  using TMP11x::Err;
  using TMP11x::ReadKind;
  using TMP11x::command::highLimit;
  using tmp11x_shared::HostChannels;
  HostChannels hw;
  tmp11x_example::BusFrames frames;
  frames.retainedTemperature = true;
  tmp11x_shared::SharedBus<HostChannels> bus(hw, 0x70, 1, frames);
  auto first = bus.binding({0x48, 0});
  auto second = bus.binding({0x48, 1});
  auto left = first.tmp117Config();
  auto right = second.tmp117Config();
  CHECK(left.i2cWrite == right.i2cWrite && left.i2cWriteRead == right.i2cWriteRead && left.i2cUser != right.i2cUser);
  left.settings.mode = right.settings.mode = TMP11x::Mode::SHUTDOWN;
  left.settings.limits.highCounts = 30 * 128;
  TMP11x::TMP11x a, b;
  TMP11x::OperationToken ta, tb;
  TMP11x::OperationResult ra, rb;
  constexpr std::uint32_t timeoutMs = 5000;
  const auto traffic = [&] {
    const auto counts = bus.snapshot();
    return counts.reads + counts.dataWrites + counts.muxWrites;
  };
  const auto forgetPointers = [&] {
    a.invalidateRetainedPointer();
    b.invalidateRetainedPointer();
  };
  // Service one slot for a bounded number of turns. Both jobs use the same host clock.
  const auto service = [&](TMP11x::TMP11x& sensor, bool park = false) {
    for (unsigned turn = 0; turn < 64 && sensor.operationActive(); ++turn) {
      if (const auto wake = sensor.getOperationSnapshot().nextPollAtMs) {
        if (park) return;
        const auto delay = *wake - first.nowMs();
        if (delay <= INT32_MAX) hw.clockUs += 1000ULL * delay;
      }
      const auto before = bus.snapshot();
      const auto status = sensor.poll(0, 1);
      CHECK(sensor.operationActive() ? status.inProgress() : status.ok());
      const auto after = bus.snapshot();
      CHECK(after.reads + after.dataWrites <= before.reads + before.dataWrites + 1);
      CHECK(after.muxWrites <= before.muxWrites + 1);
      if (after.muxWrites != before.muxWrites) forgetPointers();
    }
    CHECK(sensor.resultPending());
  };

  CHECK(a.bind(left).ok() && b.bind(right).ok());
  CHECK(a.startInitialize(0, timeoutMs, ta).inProgress());
  CHECK(b.startInitialize(0, timeoutMs, tb).inProgress() && traffic() == 0);
  service(a);
  service(b);
  CHECK(a.takeResult(tb, ra).is(Err::TOKEN_MISMATCH));
  CHECK(a.takeResult(ta, ra).ok() && ra.status.ok());
  CHECK(b.takeResult(tb, rb).ok() && rb.status.ok());
  right.settings.limits.highCounts = 40 * 128;
  CHECK(b.startConfigure(right, 0, timeoutMs, tb).inProgress());
  service(b);
  CHECK(b.takeResult(tb, rb).ok() && rb.status.ok() && rb.writePossible);
  CHECK(hw.channels[0].words[highLimit] == 30 * 128 && hw.channels[1].words[highLimit] == 40 * 128);

  // Let B run during A's conversion. Reaching A's wake tick alone cannot finish it.
  CHECK(a.startRead(ReadKind::ONE_SHOT, 0, timeoutMs, ta).inProgress());
  service(a, true);
  const auto wake = a.getOperationSnapshot().nextPollAtMs;
  CHECK(wake && *wake > first.nowMs() && hw.channels[0].shots == 1);
  CHECK(b.startRead(ReadKind::ONE_SHOT, 0, timeoutMs, tb).inProgress());
  service(b);
  CHECK(first.nowMs() >= *wake && a.operationActive() && a.getOperationSnapshot().nextPollAtMs == wake);
  service(a);
  CHECK(a.takeResult(ta, ra).ok() && ra.status.ok() && ra.sample && ra.sample->freshConversion);
  CHECK(b.takeResult(tb, rb).ok() && rb.status.ok() && rb.sample && rb.sample->freshConversion);
  CHECK(ra.sample->timestampValid && rb.sample->timestampValid && ra.sample->observedAtMs >= *wake);
  CHECK(ra.sample->celsius == 25.0 && rb.sample->celsius == -1.0 && hw.channels[1].shots == 1);

  // A foreign mux selection loses pointer continuity. Possible access to A also loses its profile.
  const auto parked = traffic();
  hw.mask = 2;
  bus.invalidateRoute();
  forgetPointers();
  TMP11x::Sample sample;
  CHECK(a.readRetainedTemperature(sample).is(Err::MEASUREMENT_NOT_READY));
  hw.channels[0].words[highLimit] = 0;
  CHECK(a.invalidateDeviceState().ok() && !a.isInitialized() && b.isInitialized());
  CHECK(a.startRecover(0, timeoutMs, ta).inProgress());
  CHECK(a.cancel().is(Err::CANCELLED) && a.takeResult(ta, ra).ok());
  CHECK(ra.status.is(Err::CANCELLED) && !ra.writePossible && !ra.callbackCount && traffic() == parked);
  CHECK(a.startRecover(0, timeoutMs, ta).inProgress());
  service(a);
  CHECK(a.takeResult(ta, ra).ok() && ra.status.ok() && a.isInitialized() && bus.routeSelected(0));
  CHECK(hw.channels[0].words[highLimit] == 30 * 128 && hw.channels[1].words[highLimit] == 40 * 128);
  CHECK(b.getLastSample(sample).ok() && sample.celsius == -1.0);

  // The host refuses receives. Leave the failed bus idle without retry or replay.
  CHECK(a.readLatest(sample).ok() && sample.celsius == 25.0);
  const auto beforeFault = traffic();
  CHECK(a.readRetainedTemperature(sample).is(Err::I2C_ERROR));
  CHECK(traffic() == beforeFault + 1);
  bus.invalidateRoute();
  forgetPointers();
  hw.clockUs += 10000000;
  CHECK(a.healthSnapshot().totalFailures == 1 && b.healthSnapshot().totalFailures == 0);
  CHECK(!a.operationActive() && !b.operationActive() && bus.snapshot().retainedReads == 1);
  CHECK(a.unbind().ok() && b.unbind().ok() && !a.isBound() && !b.isBound());
  CHECK(traffic() == beforeFault + 1);
  std::puts("shared owner OK");
}
