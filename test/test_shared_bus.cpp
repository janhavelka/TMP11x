#include "../examples/shared_bus/Consumer.h"
#include "support/FakeTmp11xDevice.h"
#include "support/AdapterRegisters.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {
using namespace tmp11x_shared;
using TMP11x::Err;
using TMP11x::Status;
using TMP11x::test::FakeTmp11xBus;
using TMP11x::test::FakeTmp11xDevice;

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "%s:%d: %s\n", __func__, __LINE__, #expr); std::abort(); } } while (false)

struct Hardware {
  using Handle = unsigned;
  FakeTmp11xDevice chips[2]{FakeTmp11xDevice(TMP11x::Model::TMP117), FakeTmp11xDevice(TMP11x::Model::TMP117)};
  FakeTmp11xBus routes[2];
  std::uint64_t us = UINT64_C(0xFFFFFFF8) * 1000;
  mutable unsigned clockCalls{};
  unsigned mask{}, lookupUs{}, muxUs{}, sensorUs{};
  int muxError{}, muxTimeoutMs{};
  std::uint8_t* sdkBuffer{};
  std::uint64_t readyAt[2]{};
  unsigned shotCount[2]{};

  Hardware() {
    for (unsigned i = 0; i < 2; ++i) {
      chips[i].words[15] = 0x2117;
      CHECK(routes[i].attach(0x48, chips[i]));
    }
  }
  std::uint64_t nowUs() const { ++clockCalls; return us; }
  Handle device(std::uint8_t addr) {
    us += lookupUs;
    if (addr == 0) return 0x100;
    if (addr == 0x0C) return addr;
    return addr == 0x48 ? addr : 0;
  }
  Status selectMask(const std::uint8_t* value, int ms) {
    CHECK(ms > 0 && (*value == 1 || *value == 2));
    muxTimeoutMs = ms;
    us += muxUs;
    mask = *value;  // A failed selector write can still change the pins.
    return muxError ? Status::Error(Err::I2C_ERROR, "mux NACK", muxError) : Status::Ok();
  }
  Status read(Handle addr, const std::uint8_t* ptr, std::uint8_t* rx, int ms) {
    CHECK(mask == 1 || mask == 2);
    sdkBuffer = rx;
    us += sensorUs;
    return FakeTmp11xBus::writeRead(static_cast<std::uint8_t>(addr), ptr, 1, rx, 2, ms, &routes[mask - 1]);
  }
  Status receive(Handle addr, std::uint8_t* rx, std::size_t len, std::size_t& count, int ms) {
    CHECK(mask == 1 || mask == 2);
    sdkBuffer = rx;
    us += sensorUs;
    return FakeTmp11xBus::receive(static_cast<std::uint8_t>(addr), rx, len, count, ms, &routes[mask - 1]);
  }
  Status write(Handle addr, const std::uint8_t* frame, std::size_t len, int ms) {
    CHECK(mask == 1 || mask == 2);
    const unsigned i = mask - 1;
    if (addr == 0x100) return FakeTmp11xBus::generalCall(0, frame, len, ms, &routes[i]);
    CHECK(len == 3);
    if (frame[0] == 1 && (frame[1] & 0x0C) == 0x0C) {
      ++shotCount[i];
      readyAt[i] = us + 135000;
    }
    return FakeTmp11xBus::write(static_cast<std::uint8_t>(addr), frame, 3, ms, &routes[i]);
  }
  void advance() {
    us += 1000;
    for (unsigned i = 0; i < 2; ++i) {
      if (readyAt[i] && us >= readyAt[i]) {
        readyAt[i] = 0;
        for (unsigned n = 0; n < 8; ++n) CHECK(chips[i].addOneShotConversion(i == 0 ? 3200 : -128));
      }
    }
  }
};

constexpr Endpoint first{0x48, 0}, second{0x48, 1};
struct Fixture {
  Hardware hw;
  SharedBus<Hardware> bus{hw, 0x70, 5};
  Consumer<Hardware> app{bus, first, second};
  void start() {
    CHECK(app.bind() && app.start());
    CHECK(bus.snapshot().muxWrites == 0 && hw.routes[0].trace.empty() && hw.routes[1].trace.empty());
  }
  void turn() {
    const auto before = hw.routes[0].trace.size() + hw.routes[1].trace.size();
    app.poll();
    CHECK(hw.routes[0].trace.size() + hw.routes[1].trace.size() <= before + 1);
    hw.advance();
  }
  void finish() {
    for (unsigned turnCount = 0; turnCount < 11000 && !app.done(); ++turnCount) turn();
    CHECK(app.done());
  }
};

void registerPolicy() {
  using TMP11x::Model;
  Fixture f;
  auto a = f.bus.binding(first);
  auto b = f.bus.binding(second);
  const auto protectedDevice = a.tmp11xConfig(Model::TMP116N);
  f.hw.chips[0].model = Model::TMP116N;
  const auto offsetDevice = b.tmp117Config();
  for (auto model : {Model::TMP116, Model::TMP116N, Model::TMP117, Model::TMP117M, Model::TMP117N, Model::TMP119}) {
    CHECK(adapter_test::refusesProtectedFrames(a.tmp11xConfig(model)));
  }
  CHECK(!f.bus.snapshot().muxWrites && !f.hw.mask && !f.bus.snapshot().dataWrites);
  CHECK(adapter_test::mappedWords(offsetDevice));
  CHECK(adapter_test::refusesProtectedFrames(protectedDevice));
  CHECK(f.hw.mask == 2 && f.bus.snapshot().muxWrites == 1 && f.hw.routes[0].trace.empty());
  CHECK(f.hw.chips[1].words[7] == 0xFE80 && f.bus.snapshot().dataWrites == 1);
  CHECK(adapter_test::mappedWords(protectedDevice));
  CHECK(f.hw.mask == 1 && f.bus.snapshot().muxWrites == 2 && f.bus.snapshot().dataWrites == 1);
}

void scratchFrames() {
  using TMP11x::Model;
  Fixture disabled;
  auto other = disabled.bus.binding(second);
  for (auto model : {Model::TMP116, Model::TMP116N, Model::TMP117, Model::TMP117M, Model::TMP117N, Model::TMP119}) {
    Hardware hw;
    auto& chip = hw.chips[1];
    chip.model = model;
    const bool four = model == Model::TMP116 || model == Model::TMP116N;
    chip.words[15] = four ? 0x1116 : 0x2117;
    chip.generalCallImage = chip.words;
    SharedBus<Hardware> bus(hw, 0x70, 5, {false, false, false, true});
    auto binding = bus.binding(second);
    auto c = binding.tmp11xConfig(model);
    CHECK(adapter_test::refusesInvalidScratchFrames(c, other.tmp11xConfig(model)));
    CHECK(!bus.snapshot().muxWrites && !hw.mask && !disabled.bus.snapshot().muxWrites && !disabled.hw.mask);
    c.timeUser = &hw;
    c.nowMs = [](void* user) {
      auto& hardware = *static_cast<Hardware*>(user);
      hardware.advance();
      return static_cast<std::uint32_t>(hardware.nowUs() / 1000);
    };
    TMP11x::TMP11x sensor;
    CHECK(sensor.bind(c).ok());
    std::uint8_t index = 0;
    for (const std::uint8_t pointer : {5, 6, 7, 8}) {
      if (!adapter_test::scratchPointer(model, pointer)) continue;
      chip.armScratch(pointer);
      TMP11x::ScratchResult result;
      CHECK(sensor.writeEepromScratch(++index, 0xFE80, TMP11x::TraceabilityLoss::ACKNOWLEDGE, result).ok());
      CHECK(result.attempted() && result.original.words[index - 1].pointer == pointer);
      CHECK(result.original.words[index - 1].raw == 0);
      if (index > 1) CHECK(result.original.words[index - 2].raw == 0xFE80);
      CHECK(hw.mask == 2 && chip.words[pointer] == 0xFE80 && chip.cycles[pointer] == 0);
    }
    CHECK(bus.snapshot().muxWrites == 1 && hw.routes[0].trace.empty());
    CHECK(bus.snapshot().dataWrites == (four ? 4u : 3u));
  }
}

void sessionFrames() {
  using TMP11x::Model;
  Fixture disabled;
  auto other = disabled.bus.binding(second);
  for (auto model : {Model::TMP116, Model::TMP116N, Model::TMP117, Model::TMP117M, Model::TMP117N, Model::TMP119}) {
    Hardware hw;
    auto& chip = hw.chips[1];
    chip.model = model;
    chip.generalCallImage = chip.words;
    SharedBus<Hardware> bus(hw, 0x70, 5, {false, false, false, false, true});
    auto binding = bus.binding(second);
    const auto c = binding.tmp11xConfig(model);
    const std::uint8_t invalid[]{4, 0x80, 0};
    CHECK((!decltype(binding)::write<Model::UNSELECTED, tmp11x_example::WriteClass::SESSION>(
        c.i2cAddress, invalid, 3, 1000, c.i2cUser).ok()));
    CHECK(adapter_test::refusesInvalidSessionFrames(c, other.tmp11xConfig(model)));
    CHECK(!bus.snapshot().muxWrites && !hw.mask && !disabled.hw.mask);

    chip.armSession(0x01EE);
    const auto read = [&](std::uint8_t pointer, std::uint8_t high) {
      std::uint8_t rx[2]{};
      CHECK(c.i2cWriteRead(0x48, &pointer, 1, rx, 2, 1000, c.i2cUser).ok());
      CHECK(rx[0] == high && !rx[1]);
    };
    read(4, 0);
    const std::uint8_t shutdown[]{1, 4, 0};
    CHECK(c.i2cWrite(0x48, shutdown, 3, 1000, c.i2cUser).ok());
    read(1, 4);
    read(4, 0);
    const std::uint8_t unlock[]{4, 0x80, 0};
    CHECK(c.i2cSessionWrite(0x48, unlock, 3, 1000, c.i2cUser).ok());
    read(4, 0x80);
    for (const std::uint8_t pointer : {1, 2, 3, 5, 6, 7, 8}) {
      const std::uint8_t frame[]{pointer, 4, 0};
      CHECK(c.i2cSessionWrite(0x48, frame, 3, 1000, c.i2cUser).ok());
      chip.advanceMs(7);
      read(4, 0x80);
      CHECK(chip.cycles[pointer] == 1);
    }
    CHECK(bus.snapshot().muxWrites == 1 && hw.routes[0].trace.empty() && bus.snapshot().dataWrites == 9);
  }
}

void optionalFrames() {
  for (unsigned flags = 0; flags < 32; ++flags) {
    const tmp11x_example::BusFrames enabled{bool(flags & 1), bool(flags & 2), bool(flags & 4), bool(flags & 8), bool(flags & 16)};
    Hardware hw;
    auto& route = hw.routes[1];
    route.allowAlertResponse = enabled.alertResponse;
    route.allowGeneralCall = enabled.generalCallReset;
    route.allowRetainedTemperature = enabled.retainedTemperature;
    SharedBus<Hardware> bus(hw, 0x70, 5, enabled);
    auto binding = bus.binding(second);
    const auto c = binding.tmp117Config();
    CHECK(bool(c.i2cScratchWrite) == enabled.scratchWrite);
    CHECK(bool(c.i2cSessionWrite) == enabled.sessionWrite);
    CHECK(bool(c.i2cGeneralCall) == enabled.generalCallReset);
    CHECK(bool(c.i2cReceive) == (enabled.alertResponse || enabled.retainedTemperature));
    CHECK(adapter_test::refusesProtectedFrames(c));
    const std::uint8_t reset = 6, temp = 0;
    std::uint8_t rx[2]{};
    std::size_t count = 9;
    const auto receive = decltype(binding)::receive;
    const auto broadcast = decltype(binding)::generalCall;
    CHECK(broadcast(0x48, &reset, 1, 1000, &binding).is(Err::I2C_NOT_STARTED));
    CHECK(!receive(0x0C, rx, 2, count, 1000, &binding).ok() && count == 0);
    CHECK(!receive(0x48, rx, 2, count, 1000, &binding).ok());
    CHECK(!bus.snapshot().muxWrites && !hw.mask);
    CHECK(broadcast(0, &reset, 1, 1000, &binding).ok() == enabled.generalCallReset);
    if (enabled.generalCallReset) {
      CHECK(hw.mask == 2 && route.trace.back().address == 0);
      CHECK(route.trace.back().tx == std::vector<std::uint8_t>{6});
    }
    hw.chips[1].activeAlertHigh = true;
    CHECK(receive(0x0C, rx, 1, count, 1000, &binding).ok() == enabled.alertResponse);
    if (enabled.alertResponse) {
      CHECK(count == 1 && rx[0] == 0x91 && hw.mask == 2 && route.trace.back().address == 0x0C);
      CHECK(route.trace.back().tx.empty() && route.trace.back().rx.size() == 1);
    }
    CHECK(bus.snapshot().muxWrites == unsigned(enabled.generalCallReset || enabled.alertResponse));
    hw.chips[1].words[0] = 0xFEDC;
    CHECK(c.i2cWriteRead(0x48, &temp, 1, rx, 2, 1000, &binding).ok());
    CHECK(receive(0x48, rx, 2, count, 1000, &binding).ok() == enabled.retainedTemperature);
    if (enabled.retainedTemperature) {
      CHECK(count == 2 && rx[0] == 0xFE && rx[1] == 0xDC && hw.sdkBuffer != rx);
      CHECK(route.trace.back().tx.empty() && route.trace.back().rx.size() == 2);
    }
    const auto attempts = bus.snapshot();
    CHECK(attempts.muxWrites == 1 && attempts.pointerWrites == 1 && hw.routes[0].trace.empty());
    CHECK(attempts.dataWrites == unsigned(enabled.generalCallReset));
    CHECK(attempts.generalCalls == attempts.dataWrites && attempts.alertResponses == unsigned(enabled.alertResponse));
    CHECK(attempts.retainedReads == unsigned(enabled.retainedTemperature));
    CHECK(attempts.reads == 1u + unsigned(enabled.alertResponse) + unsigned(enabled.retainedTemperature));
  }
}

void independentReceives() {
  for (const bool alertOnly : {false, true}) {
    Hardware hw;
    hw.routes[0].allowRetainedTemperature = !alertOnly;
    hw.routes[0].allowAlertResponse = alertOnly;
    SharedBus<Hardware> bus(hw, 0x70, 5, {false, alertOnly, !alertOnly});
    auto a = bus.binding(first);
    auto c = a.tmp117Config();
    c.timeUser = &hw;
    c.nowMs = [](void* ctx) {
      auto& hardware = *static_cast<Hardware*>(ctx);
      hardware.us += 1000;
      return static_cast<std::uint32_t>(hardware.us / 1000);
    };
    TMP11x::TMP11x sensor;
    TMP11x::Sample sample;
    CHECK(sensor.begin(c).ok() && sensor.readLatest(sample).ok());
    const auto reads = bus.snapshot().reads;
    const auto failures = sensor.healthSnapshot().totalFailures;
    TMP11x::TMP11x* participants[]{&sensor};
    TMP11x::AlertResponse replies[1]{};
    if (alertOnly) {
      CHECK(sensor.readRetainedTemperature(sample).is(Err::UNSUPPORTED));
      CHECK(sensor.healthSnapshot().totalFailures == failures && bus.snapshot().reads == reads);
      hw.chips[0].activeAlertHigh = true;
      CHECK(TMP11x::scanAlertResponses(c, participants, 1, replies, 1).responseCount == 1);
    } else {
      const auto scan = TMP11x::scanAlertResponses(c, participants, 1, replies, 1);
      CHECK(scan.status.is(Err::UNSUPPORTED) && !scan.callbackCount && bus.snapshot().reads == reads);
      CHECK(sensor.readRetainedTemperature(sample).ok());
    }
    CHECK(bus.snapshot().reads == reads + 1);
  }
}

void selectorNackDuringScan() {
  struct MissingMux : Hardware {
    Status selectMask(const std::uint8_t*, int) {
      return Status::Error(Err::I2C_NACK_ADDR, "Mux absent", 17);
    }
  } hw;
  SharedBus<MissingMux> bus(hw, 0x70, 5, {false, true, false});
  auto binding = bus.binding(first);
  const auto c = binding.tmp117Config();
  TMP11x::AlertResponse replies[1]{};
  const auto scan = TMP11x::scanAlertResponses(c, nullptr, 0, replies, 1);
  CHECK(scan.stop == TMP11x::AlertScanStop::INDETERMINATE);
  CHECK(scan.status.is(Err::I2C_ERROR) && scan.status.detail == 17);
  CHECK(scan.callbackCount == 1 && !scan.responseCount && !scan.lastReceived);
  CHECK(bus.snapshot().muxWrites == 1 && !bus.snapshot().reads && !bus.routeSelected(0));
  CHECK(!bus.snapshot().alertResponses);
}

void retainedRoute() {
  Hardware hw;
  hw.routes[0].allowRetainedTemperature = true;
  hw.routes[0].allowGeneralCall = true;
  hw.routes[0].allowAlertResponse = true;
  SharedBus<Hardware> bus(hw, 0x70, 5, {true, true, true});
  auto a = bus.binding(first);
  auto alias = bus.binding(first);
  auto b = bus.binding(second);
  const auto c = a.tmp117Config();
  std::uint8_t rx[2]{};
  std::size_t count{};
  const auto selectTemp = [&](const TMP11x::Config& binding) {
    const std::uint8_t temp = 0;
    CHECK(binding.i2cWriteRead(0x48, &temp, 1, rx, 2, 1000, binding.i2cUser).ok());
  };
  const auto lost = [&] {
    const auto before = bus.snapshot();
    CHECK(c.i2cReceive(0x48, rx, 2, count, 1000, &a).is(Err::I2C_BUS) && count == 0);
    CHECK(bus.snapshot().muxWrites == before.muxWrites && bus.snapshot().reads == before.reads);
  };
  selectTemp(c);
  bus.invalidateRoute();
  lost();
  selectTemp(c);
  selectTemp(b.tmp117Config());
  lost();
  hw.chips[0].activeAlertHigh = false;
  CHECK(c.i2cReceive(0x0C, rx, 1, count, 1000, &a).ok() && bus.routeSelected(0));
  lost();  // ARA switched back, but no fresh selection of TEMP.
  selectTemp(c);
  selectTemp(alias.tmp117Config());
  lost();
  selectTemp(c);
  CHECK(c.i2cReceive(0x48, rx, 2, count, 1000, &a).ok() && count == 2);
  CHECK(c.i2cReceive(0x0C, rx, 2, count, 1000, &a).is(Err::INVALID_PARAM) && !count);
  CHECK(c.i2cReceive(0x48, rx, 2, count, 1000, &a).ok());
  const std::uint8_t reset = 6;
  CHECK(c.i2cGeneralCall(0, &reset, 1, 1000, &a).ok());
  lost();
  hw.muxError = 259;
  const auto other = b.tmp117Config();
  CHECK(other.i2cGeneralCall(0, &reset, 1, 1000, &b).is(Err::I2C_NOT_STARTED));
  CHECK(bus.snapshot().generalCalls == 1);
  CHECK(bus.snapshot().dataWrites == 1 && !bus.routeSelected(0) && !bus.routeSelected(1));
}

void parkUntilWake() {
  Fixture f;
  f.hw.us = UINT64_C(0xFFFFFFFC) * 1000;
  f.start();
  f.turn();  // First ID. Wake tick wraps to zero.
  f.hw.advance();
  f.turn();  // Second ID. Wake at tick 2.
  const auto calls = f.hw.clockCalls;
  f.turn();  // Both parked. Only the owner's clock runs.
  CHECK(f.hw.clockCalls == calls + 1 && f.bus.snapshot().reads == 2);
  f.turn();  // First guard at zero.
  CHECK(f.hw.routes[0].trace.size() == 2 && f.hw.routes[0].trace.back().tx[0] == 4);
  f.turn();  // Give the second device's unused turn to the first.
  CHECK(f.hw.routes[0].trace.size() == 3 && f.hw.routes[1].trace.size() == 1);
  f.turn();
  CHECK(f.hw.routes[1].trace.size() == 2 && f.hw.routes[1].trace.back().tx[0] == 4);
  f.finish();
  CHECK(f.app.ok());
}

void interleavedShots() {
  Fixture f;
  f.start();
  f.finish();
  CHECK(f.app.ok() && f.bus.snapshot().muxWrites > 2);
  for (unsigned i = 0; i < 2; ++i) {
    const auto& r = f.app.receipt(i);
    CHECK(r.hasSample && r.freshConversion && r.timestampValid && r.writePossible);
    CHECK(r.celsius == (i == 0 ? 25.0 : -1.0));
    CHECK(r.observedAtMs < 1000);  // Both jobs crossed the unsigned millisecond wrap.
    CHECK(f.hw.shotCount[i] == 1);
  }
  CHECK(f.app.receipt(0).observedAtMs != f.app.receipt(1).observedAtMs);
  CHECK(f.hw.routes[0].trace.back().tx[0] == 0 && f.hw.routes[1].trace.back().tx[0] == 0);
}

enum class CancelAt { firstRoute, initialized, shot };

void cancelOneDevice(CancelAt boundary) {
  Fixture f;
  f.start();
  for (unsigned n = 0; n < 1500; ++n) {
    if (boundary == CancelAt::firstRoute && f.hw.mask == 1) break;
    if (boundary == CancelAt::initialized && f.app.receipt(0).writePossible) break;
    if (boundary == CancelAt::shot && f.hw.shotCount[0]) break;
    f.turn();
  }
  const bool afterShot = boundary == CancelAt::shot;
  CHECK(f.hw.shotCount[0] == unsigned(afterShot));
  if (boundary == CancelAt::initialized) CHECK(f.app.receipt(0).writePossible);
  const unsigned previousMask = f.hw.mask;
  const auto before = f.bus.snapshot();
  const auto count = f.hw.routes[0].trace.size();
  f.app.cancel(0);
  const auto after = f.bus.snapshot();
  CHECK(before.muxWrites == after.muxWrites && before.reads == after.reads && before.dataWrites == after.dataWrites);
  CHECK(previousMask != 0 && f.hw.mask == previousMask && !f.app.receipt(0).hasSample);
  CHECK(std::strcmp(f.app.receipt(0).status, "CANCELLED") == 0);
  CHECK(f.app.receipt(0).writePossible == (boundary != CancelAt::firstRoute));
  f.finish();
  CHECK(!f.app.ok() && f.app.receipt(1).freshConversion && f.hw.shotCount[1] == 1);
  CHECK(f.hw.routes[0].trace.size() == count);
  if (afterShot) CHECK(f.hw.chips[0].words[0] == 3200);  // Abandoned conversion can complete.
}

void routeContinuity() {
  Fixture f;
  auto a = f.bus.binding(first);
  auto b = f.bus.binding(second);
  const auto readId = [](const TMP11x::Config& config, std::uint32_t ms = 1000) {
    const std::uint8_t ptr = 15;
    std::uint8_t rx[2]{};
    return config.i2cWriteRead(0x48, &ptr, 1, rx, 2, ms, config.i2cUser);
  };
  CHECK(readId(a.tmp117Config()).ok() && f.bus.routeSelected(0));
  CHECK(readId(a.tmp117Config()).ok() && f.bus.snapshot().muxWrites == 1);
  for (auto mask : {0u, 2u}) {  // Mux reset, then a foreign selection of the other channel.
    f.hw.mask = mask;
    const auto writes = f.bus.snapshot().muxWrites;
    f.bus.invalidateRoute();
    CHECK(!f.bus.routeSelected(0) && !f.bus.routeSelected(1));
    CHECK(readId(a.tmp117Config()).ok() && f.hw.mask == 1 && f.bus.routeSelected(0));
    CHECK(f.bus.snapshot().muxWrites == writes + 1 && f.hw.routes[1].trace.empty());
  }
  f.hw.lookupUs = 70001;
  CHECK(readId(b.tmp117Config(), 200).is(Err::I2C_TIMEOUT));  // Insufficient selector grant.
  CHECK(!f.bus.routeSelected(0) && !f.bus.routeSelected(1) && f.bus.snapshot().muxWrites == 3);
  f.hw.lookupUs = 0;
  CHECK(readId(a.tmp117Config()).ok() && f.bus.snapshot().muxWrites == 4);
  f.hw.muxError = 259;
  CHECK(readId(b.tmp117Config()).is(Err::I2C_ERROR));
  CHECK(!f.bus.routeSelected(0) && !f.bus.routeSelected(1) && f.hw.routes[1].trace.empty());
}

void failedReadRouteAccounting() {
  Fixture f;
  auto binding = f.bus.binding(first);
  TMP11x::TMP11x sensor;
  CHECK(sensor.bind(binding.tmp117Config()).ok());
  TMP11x::OperationToken token;
  CHECK(sensor.startInitialize(0, 1000, token).inProgress());
  f.hw.muxError = 259;
  CHECK(sensor.poll(0, 1).is(Err::I2C_ERROR));
  TMP11x::OperationResult result;
  CHECK(sensor.takeResult(token, result).ok());
  CHECK(result.callbackCount == 1 && result.targetAttemptCount() == 1 && !result.writeRefusal);
  CHECK(result.lastPhysicalStatus && result.lastPhysicalStatus->detail == 259);
  CHECK(sensor.healthSnapshot().totalFailures == 1);
  CHECK(f.bus.snapshot().muxWrites == 1 && !f.bus.snapshot().reads && f.hw.routes[0].trace.empty());
}

void refusedTargetWrite() {
  for (bool muxFailed : {false, true}) {
    Fixture f;
    auto a = f.bus.binding(first);
    const auto config = a.tmp117Config();
    const std::uint8_t frame[]{1, 0x06, 0x20};
    if (muxFailed) f.hw.muxError = 259;
    else f.hw.muxUs = 100000;  // A successful selector leaves too little for the target.
    const auto status = config.i2cWrite(0x48, frame, 3, 200, config.i2cUser);
    CHECK(status.is(Err::I2C_NOT_STARTED) && f.bus.routeSelected(0) == !muxFailed);
    CHECK(f.bus.snapshot().muxWrites == 1 && !f.bus.snapshot().dataWrites && f.hw.routes[0].trace.empty());
    if (muxFailed) CHECK(status.detail == 259);
    else {
      CHECK(config.i2cWrite(0x48, frame, 3, 200, config.i2cUser).ok());
      CHECK(f.bus.snapshot().muxWrites == 1 && f.bus.snapshot().dataWrites == 1);
    }
  }
}

void failedTargetWrite() {
  Fixture f;
  auto a = f.bus.binding(first);
  const auto config = a.tmp117Config();
  f.hw.routes[0].script.push_back({Status::Error(Err::I2C_NACK_DATA, "target NACK")});
  const std::uint8_t frame[]{1, 0x06, 0x20};
  CHECK(config.i2cWrite(0x48, frame, 3, 1000, config.i2cUser).is(Err::I2C_NACK_DATA));
  CHECK(f.bus.snapshot().muxWrites == 1 && f.bus.snapshot().dataWrites == 1 && !f.bus.routeSelected(0));
}

void failedRouteOrTransfer(unsigned scenario) {
  Fixture f;
  auto a = f.bus.binding(first);
  auto b = f.bus.binding(second);
  auto config = a.tmp117Config();
  const std::uint8_t ptr = 15;
  std::uint8_t rx[]{0xAA, 0x55};
  if (scenario == 0) f.hw.muxError = 259;
  else if (scenario == 1) f.hw.muxUs = 250000;  // Selector expires inside the 1 s callback.
  else f.hw.sensorUs = 1000001;
  const auto status = config.i2cWriteRead(0x48, &ptr, 1, rx, 2, 1000, config.i2cUser);
  CHECK(status.is(scenario ? Err::I2C_TIMEOUT : Err::I2C_ERROR));
  CHECK(!f.bus.routeSelected(0));
  if (scenario == 0) CHECK(status.detail == 259);
  CHECK(f.bus.snapshot().reads == (scenario == 2 ? 1U : 0U));
  CHECK(f.bus.snapshot().muxWrites == 1 && rx[0] == 0xAA && rx[1] == 0x55);
  if (scenario == 2) {
    CHECK(f.hw.sdkBuffer && f.hw.sdkBuffer != rx);
    f.hw.sdkBuffer[0] = 42;  // A delayed SDK worker can only reach the isolated buffer.
  }
  config = b.tmp117Config();
  CHECK(config.i2cWriteRead(0x48, &ptr, 1, rx, 2, 1000, config.i2cUser).is(Err::I2C_BUS));
  CHECK(f.hw.routes[1].trace.empty() && f.bus.snapshot().muxWrites == 1 && rx[0] == 0xAA);
}
void successfulRouteConsumesGrant() {
  Fixture f;
  auto binding = f.bus.binding(first);
  const auto config = binding.tmp117Config();
  const std::uint8_t ptr = 15;
  std::uint8_t rx[]{0xAA, 0x55};
  const auto read = [&](std::uint32_t ms) {
    return config.i2cWriteRead(0x48, &ptr, 1, rx, 2, ms, config.i2cUser);
  };
  f.hw.muxUs = 100000;
  CHECK(read(200).is(Err::I2C_TIMEOUT));  // Only 100 ms remain for the addressed read.
  CHECK(f.bus.routeSelected(0));  // Selector succeeded and the target never started.
  CHECK(f.hw.mask == 1 && f.bus.snapshot().muxWrites == 1 && f.bus.snapshot().reads == 0);
  CHECK(rx[0] == 0xAA && rx[1] == 0x55);
  CHECK(read(200).ok() && rx[0] == 0x21 && rx[1] == 0x17);
  CHECK(f.bus.snapshot().muxWrites == 1 && f.bus.snapshot().reads == 1);
}

void selectorDeadlineIncludesLookup(int muxError) {
  Fixture f;
  auto binding = f.bus.binding(first);
  const auto config = binding.tmp117Config();
  const std::uint8_t ptr = 15;
  std::uint8_t rx[]{0xAA, 0x55};
  const auto read = [&] {
    return config.i2cWriteRead(0x48, &ptr, 1, rx, 2, 200, config.i2cUser);
  };
  for (const auto delay : {70001U, 200000U}) {
    f.hw.lookupUs = delay;
    CHECK(read().is(Err::I2C_TIMEOUT));
    CHECK(f.bus.snapshot().muxWrites == 0 && f.bus.snapshot().reads == 0);
  }
  f.hw.lookupUs = 50000;
  f.hw.muxUs = 150000;  // A physical selector finishes exactly at the outer deadline.
  f.hw.muxError = muxError;
  const Status late = read();
  CHECK(late.is(Err::I2C_TIMEOUT) && late.detail == muxError);
  CHECK(f.hw.muxTimeoutMs == 5 && f.bus.snapshot().muxWrites == 1 && f.bus.snapshot().reads == 0);
  CHECK(rx[0] == 0xAA && rx[1] == 0x55);
  auto other = f.bus.binding(second);
  const auto secondConfig = other.tmp117Config();
  CHECK(secondConfig.i2cWriteRead(0x48, &ptr, 1, rx, 2, 1000, secondConfig.i2cUser).is(Err::I2C_BUS));
  CHECK(f.bus.snapshot().muxWrites == 1 && f.bus.snapshot().reads == 0);
}
void collisions() {
  Hardware hw;
  const Endpoint root{0x48, -1}, other{0x49, -1}, bad{0x48, 8};
  CHECK(validTopology(first, &second, 0x70));
  CHECK(validTopology(root, &other, -1));
  CHECK(!validTopology(first, &first, 0x70));
  CHECK(!validTopology(root, &first, 0x70));
  CHECK(!validTopology(first, &second, -1));
  CHECK(!validTopology(first, &bad, 0x70));
  SharedBus<Hardware> bus(hw, 0x70, 1);
  Consumer<Hardware> invalid(bus, first, root);
  CHECK(!invalid.bind() && !invalid.start() && bus.snapshot().muxWrites == 0);
  Consumer<Hardware> invalidAbsent(bus, first, {0, 0});
  CHECK(!invalidAbsent.bind() && !invalidAbsent.start());
}

void rootAndDownstream() {
  struct RootAndBranch : Hardware {
    Handle device(std::uint8_t addr) const { return addr == 0x48 || addr == 0x49 ? addr : 0; }
    Status selectMask(const std::uint8_t* value, int ms) {
      CHECK(ms > 0 && (*value == 0 || *value == 4));
      mask = *value;
      return Status::Ok();
    }
    Status read(Handle addr, const std::uint8_t* ptr, std::uint8_t* rx, int ms) {
      CHECK(*ptr == 15 && ms > 0);
      CHECK((addr == 0x49 && mask == 0) || (addr == 0x48 && mask == 4));
      rx[0] = 0x21;
      rx[1] = 0x17;
      return Status::Ok();
    }
  } hw;
  hw.mask = 0xFF;  // Initial mux state is unknown to the application.
  SharedBus<RootAndBranch> bus(hw, 0x70, 1);
  auto root = bus.binding({0x49, -1});
  auto branch = bus.binding({0x48, 2});
  const auto read = [](const TMP11x::Config& c) {
    const std::uint8_t ptr = 15;
    std::uint8_t rx[2]{};
    CHECK(c.i2cWriteRead(c.i2cAddress, &ptr, 1, rx, 2, 1000, c.i2cUser).ok());
  };
  read(root.tmp117Config());
  read(branch.tmp117Config());
  read(root.tmp117Config());
  read(root.tmp117Config());
  CHECK(bus.snapshot().muxWrites == 3 && bus.snapshot().reads == 4 && hw.mask == 0);
}

void singleDirectSensor() {
  Hardware hw;
  hw.mask = 1;  // Direct wires lead to the first register fixture.
  SharedBus<Hardware> bus(hw, -1, 10);
  Consumer<Hardware> app(bus, {0x48, -1}, {0, -1});
  CHECK(app.deviceCount() == 1 && app.bind() && app.start());
  for (unsigned i = 0; i < 11000 && !app.done(); ++i) {
    app.poll();
    hw.advance();
  }
  CHECK(app.ok() && app.receipt(0).freshConversion && app.receipt(0).celsius == 25.0);
  CHECK(bus.snapshot().muxWrites == 0 && hw.shotCount[0] == 1 && hw.routes[1].trace.empty());
}
}  // namespace

int main() {
  collisions();
  registerPolicy();
  scratchFrames();
  sessionFrames();
  optionalFrames();
  independentReceives();
  selectorNackDuringScan();
  retainedRoute();
  rootAndDownstream();
  singleDirectSensor();
  routeContinuity();
  failedReadRouteAccounting();
  failedTargetWrite();
  refusedTargetWrite();
  parkUntilWake();
  interleavedShots();
  cancelOneDevice(CancelAt::firstRoute);
  cancelOneDevice(CancelAt::initialized);
  cancelOneDevice(CancelAt::shot);
  successfulRouteConsumesGrant();
  selectorDeadlineIncludesLookup(0);
  selectorDeadlineIncludesLookup(259);
  for (unsigned i = 0; i < 3; ++i) failedRouteOrTransfer(i);
}
