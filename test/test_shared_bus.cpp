#include "../examples/shared_bus/Consumer.h"
#include "support/FakeTmp11xDevice.h"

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
  std::uint64_t nowUs() const { return us; }
  Handle device(std::uint8_t addr) {
    us += lookupUs;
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
  Status write(Handle addr, const std::uint8_t* frame, int ms) {
    CHECK(mask == 1 || mask == 2);
    const unsigned i = mask - 1;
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
  rootAndDownstream();
  singleDirectSensor();
  interleavedShots();
  cancelOneDevice(CancelAt::firstRoute);
  cancelOneDevice(CancelAt::initialized);
  cancelOneDevice(CancelAt::shot);
  successfulRouteConsumesGrant();
  selectorDeadlineIncludesLookup(0);
  selectorDeadlineIncludesLookup(259);
  for (unsigned i = 0; i < 3; ++i) failedRouteOrTransfer(i);
}
