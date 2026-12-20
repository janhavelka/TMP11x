#include "../examples/arduino/WireTransport.h"
#include "../examples/arduino/Observation.h"
#include "../examples/common/ObservationProfile.h"
#include "support/AdapterRegisters.h"

#include <array>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {
constexpr tmp11x_cli::ObservationProfile reserved{"Arduino", "esp32s3", "program", 8, 100000};
static_assert(!reserved.validFrames() && !reserved.frames.sessionWrite);
using namespace tmp11x_arduino;
using TMP11x::Err;
using TMP11x::Status;

#define CHECK(condition) do { if (!(condition)) { \
  std::fprintf(stderr, "%s:%d: %s\n", __func__, __LINE__, #condition); \
  std::exit(EXIT_FAILURE); \
} } while (false)

struct Clock {
  std::uint64_t us = 0;
  std::uint32_t sampleUs = 0, samples = 0;
  std::uint32_t busyAtSample = 0;
  std::uint64_t nowUs() const { return us; }
  bool busIdle() {
    ++samples;
    us += sampleUs;
    return samples != busyAtSample;
  }
};

struct WireDouble {
  explicit WireDouble(Clock& source) : clock(source) {}
  Clock& clock;
  std::uint64_t lockUs = 0, stageUs = 0, dispatchUs = 0, cleanupUs = 0;
  std::size_t txCapacity = 3, rxCount = 2;
  std::uint8_t code = 0, address = 0;
  std::array<int, 2> received{0x80, 0xFE};
  std::size_t rxIndex = 0;
  bool locked = false, nonStop = false;
  unsigned begins = 0, releasesWithoutIO = 0;
  std::uint16_t wireMs = 0;
  std::uint8_t* halBuffer{};
  std::size_t halLength{}, halCalls{};
  Status halResult = Status::Ok();
  std::vector<std::uint8_t> tx;
  std::vector<std::vector<std::uint8_t>> frames;

  static Status receive(WireDouble& wire, std::uint8_t target, std::uint8_t* rx, std::size_t len,
                        std::size_t& count, std::uint16_t ms) {
    CHECK(!wire.locked && ms > 0);
    ++wire.halCalls;
    wire.address = target;
    wire.wireMs = ms;
    wire.halBuffer = rx;
    wire.halLength = len;
    count = wire.rxCount;
    for (std::size_t i = 0; i < std::min(count, len); ++i)
      rx[i] = static_cast<std::uint8_t>(wire.received.at(i));
    wire.clock.us += wire.dispatchUs;
    return wire.halResult;
  }

  void setTimeOut(std::uint16_t ms) { wireMs = ms; }
  void beginTransmission(std::uint8_t target) {
    CHECK(!locked);
    ++begins;
    locked = true;
    nonStop = false;
    address = target;
    tx.clear();
    clock.us += lockUs;
  }
  std::size_t write(const std::uint8_t* data, std::size_t size) {
    CHECK(locked);
    const auto accepted = std::min(txCapacity, size);
    tx.assign(data, data + accepted);
    return accepted;
  }
  std::uint8_t endTransmission(bool stop) {
    CHECK(locked);
    if (!stop) {
      nonStop = true;
      clock.us += stageUs;
      return 0;
    }
    locked = false;
    frames.push_back(tx);
    clock.us += dispatchUs;
    return code;
  }
  std::size_t requestFrom(std::uint8_t target, std::size_t count, bool stop) {
    CHECK(locked && stop && nonStop);
    locked = false;
    if (target != address) {
      // Wire.cpp's mismatch exit releases ownership before the call into HAL.
      CHECK(count == 0);
      ++releasesWithoutIO;
      return 0;
    }
    CHECK(count == 2 && tx.size() == 1);
    nonStop = false;
    frames.emplace_back(1, tx.front());
    rxIndex = 0;
    clock.us += dispatchUs;
    return rxCount;
  }
  int read() {
    CHECK(rxIndex < rxCount);
    return received.at(rxIndex++);
  }
  void flush() {
    CHECK(!locked);
    tx.clear();
    rxIndex = 0;
    clock.us += cleanupUs;
  }
};

struct Fixture {
  Clock clock;
  WireDouble wire{clock};
  using Adapter = WireTransport<WireDouble, Clock>;
  static constexpr std::uint64_t session = 0x1234567800000025ULL;
  Adapter adapter;
  explicit Fixture(tmp11x_example::BusFrames enabled = {}, std::uint32_t hz = 400000)
      : adapter(wire, clock, hz, session, enabled, WireDouble::receive) {}
  TMP11x::Config config(TMP11x::Model model, std::uint8_t address = 0x48) {
    TMP11x::Config c{};
    c.model = model;
    c.i2cAddress = address;
    c.i2cUser = &adapter;
    Adapter::configure(c);
    return c;
  }
  const TMP11x::Config words = config(TMP11x::Model::TMP117);
  std::array<std::uint8_t, 3> tx{0x02, 0xCD, 0x80};
  std::array<std::uint8_t, 2> rx{0xA1, 0xB2};
  Status write(std::uint32_t budget = 1000) {
    return config(TMP11x::Model::TMP117, 0x49).i2cWrite(0x49, tx.data(), tx.size(), budget, &adapter);
  }
  Status read(std::uint32_t budget = 1000) {
    const std::uint8_t temp = 0;
    return words.i2cWriteRead(0x48, &temp, 1, rx.data(), 2, budget, &adapter);
  }
  void checkRetired() {
    const auto begins = wire.begins;
    const auto before = adapter.snapshot();
    CHECK(write().is(Err::I2C_NOT_STARTED) && read().is(Err::I2C_BUS));
    const auto after = adapter.snapshot();
    CHECK(wire.begins == begins && !wire.locked);
    CHECK(before.pointerWrites == after.pointerWrites && before.reads == after.reads &&
          before.dataWrites == after.dataWrites);
  }
};

void exclusiveStartup() {
  struct Controller {
    bool opened = false;
    bool available = true;
    std::uint32_t configured = 100000;
    bool begin(int sda, int scl, std::uint32_t hz) {
      CHECK(sda == 8 && scl == 9 && hz == 100000);
      opened = true;
      return available;
    }
    std::uint32_t getClock() const {
      CHECK(opened && available);
      return configured;
    }
  } wire;
  CHECK(!beginOwnedWire(wire, true, 8, 9, 100000));
  CHECK(!beginOwnedWire(wire, false, 8, 9, 999));
  CHECK(!beginOwnedWire(wire, false, 8, 9, 400001));
  CHECK(!wire.opened);
  wire.available = false;
  CHECK(!beginOwnedWire(wire, false, 8, 9, 100000));
  wire.available = true;
  wire.configured = 400000;
  CHECK(!beginOwnedWire(wire, false, 8, 9, 100000));
  wire.configured = 100000;
  CHECK(beginOwnedWire(wire, false, 8, 9, 100000));
}

void timingEdges() {
  using wireTiming::timeoutFor;
  // 4 setup + 3 recovery + 8 scheduling + 2 cleanup + 2*51 clear + 1 NACK tick.
  constexpr std::uint32_t fixed = 120;
  // A read allows nine sequential full waits (lock + six commands + event + NACK).
  CHECK(timeoutFor(0, 400000, true) == 0);
  CHECK(timeoutFor(1, 400000, true) == 0);
  CHECK(timeoutFor(2, 400000, true) == 0);
  CHECK(timeoutFor(fixed + 8, 400000, true) == 0);   // zero SDK ticks
  CHECK(timeoutFor(fixed + 17, 400000, true) == 0);  // one tick, no minimum wait
  CHECK(timeoutFor(fixed + 18, 400000, true) == 2);  // at least one full ms
  CHECK(timeoutFor(fixed + 11, 400000, false) == 0);
  CHECK(timeoutFor(fixed + 12, 400000, false) == 2);
  // S3 at 1 kHz: the read needs 48*1250+300 us, the write 38*1250+300 us.
  CHECK(timeoutFor(fixed + 9 * 61, 1000, true) == 0);
  CHECK(timeoutFor(fixed + 9 * 62, 1000, true) == 62);
  CHECK(timeoutFor(fixed + 6 * 48, 1000, false) == 0);
  CHECK(timeoutFor(fixed + 6 * 49, 1000, false) == 49);
  CHECK(timeoutFor(1000, 999, true) == 0 && timeoutFor(1000, 400001, false) == 0);
  CHECK(timeoutFor(fixed + 9 * 65535U, 400000, true) == UINT16_MAX);
  CHECK(timeoutFor(fixed + 9 * 65536U, 400000, true) == UINT16_MAX);
  CHECK(timeoutFor(UINT32_MAX, 400000, true) == UINT16_MAX);
}

void slowClockAdmission() {
  // S2 at 39,063 Hz needs 1,516 us for a write and 1,836 us for a read.
  // S3 at 1 kHz needs 47,800 and 60,300 us. Lose one tick to phase in each case.
  struct Edge {
    std::uint32_t hz, writeMs, readMs;
    std::uint16_t writeTicks, readTicks;
  };
  constexpr Edge edges[] = {{39063, 138, 147, 3, 3}, {1000, 414, 678, 49, 62}};
  for (const auto& edge : edges) {
    Fixture f({}, edge.hz);
    // Both grants include one extra millisecond for ownership and the line check.
    f.wire.lockUs = 750;
    f.clock.sampleUs = 251;
    CHECK(f.write(edge.writeMs + 1).is(Err::I2C_NOT_STARTED));
    CHECK(f.read(edge.readMs + 1).is(Err::I2C_TIMEOUT));
    CHECK(f.wire.frames.empty() && f.wire.releasesWithoutIO == 2 && !f.wire.locked);
    f.clock.sampleUs = 250;
    CHECK(f.write(edge.writeMs + 1).ok() && f.wire.wireMs == edge.writeTicks);
    CHECK(f.read(edge.readMs + 1).ok() && f.wire.wireMs == edge.readTicks);
    const auto counts = f.adapter.snapshot();
    CHECK(counts.dataWrites == 1 && counts.pointerWrites == 1 && counts.reads == 1);
  }
}

void frameAndCounterCases() {
  Fixture f;
  CHECK(f.read().ok() && f.rx[0] == 0x80 && f.rx[1] == 0xFE);
  CHECK(f.wire.frames.front() == std::vector<std::uint8_t>{0} && f.wire.address == 0x48);
  CHECK(f.write().ok() && f.wire.address == 0x49);
  CHECK((f.wire.frames.back() == std::vector<std::uint8_t>{2, 0xCD, 0x80}));
  const auto counts = f.adapter.snapshot();
  CHECK(counts.pointerWrites == 1 && counts.reads == 1 && counts.dataWrites == 1);
  CHECK(!counts.saturated && counts.otherTransfers == 0 && f.wire.frames.size() == 2);

  CHECK(f.words.i2cWrite(0, f.tx.data(), 3, 1000, &f.adapter).is(Err::INVALID_PARAM));
  CHECK(f.words.i2cWrite(0x48, f.tx.data(), 1, 1000, &f.adapter).is(Err::INVALID_PARAM));
  f.tx[0] = 4;
  CHECK(f.write().is(Err::INVALID_PARAM));
  f.tx[0] = 0x0B;
  CHECK(f.words.i2cWriteRead(0x48, f.tx.data(), 1, f.rx.data(), 2, 1000, &f.adapter).is(Err::INVALID_PARAM));
  CHECK(f.wire.begins == 2);
  TransferCounts saturated;
  saturated.reads = UINT32_MAX - 1;
  saturated.increment(saturated.reads);
  saturated.increment(saturated.reads);
  CHECK(saturated.saturated && saturated.reads == UINT32_MAX);
}

void shortAndErrorCases() {
  Fixture f;
  CHECK(f.write(100).is(Err::I2C_NOT_STARTED) && !f.wire.begins);
  for (std::size_t n = 0; n < 3; ++n) {
    f.wire.txCapacity = n;
    const auto status = f.write();
    CHECK(status.is(Err::I2C_NOT_STARTED) && status.detail == static_cast<std::int32_t>(n));
    CHECK(f.wire.frames.empty() && !f.wire.locked && f.adapter.snapshot().dataWrites == 0);
  }
  f.wire.txCapacity = 0;
  CHECK(f.read().is(Err::I2C_SHORT_TRANSFER));
  CHECK(f.wire.releasesWithoutIO == 4 && f.wire.frames.empty());
  f.wire.txCapacity = 3;
  CHECK(f.read().ok());  // Rejected staging never reached the backend.
  for (const std::size_t n : {0U, 1U}) {
    Fixture shortRx;
    shortRx.wire.rxCount = n;
    const auto status = shortRx.read();
    CHECK(status.is(Err::I2C_SHORT_TRANSFER) && status.detail == static_cast<std::int32_t>(n));
    CHECK(shortRx.rx[0] == 0xA1 && shortRx.rx[1] == 0xB2 && shortRx.adapter.snapshot().reads == 1);
    shortRx.checkRetired();
  }
  f.wire.received[1] = -1;
  CHECK(f.read().is(Err::I2C_SHORT_TRANSFER));
  CHECK(f.rx[0] == 0x80 && f.rx[1] == 0xFE);
  f.checkRetired();
  for (std::uint8_t code : std::array<std::uint8_t,3>{2, 4, 5}) {
    Fixture failedWrite;
    failedWrite.wire.code = code;
    const auto status = failedWrite.write();
    CHECK(status.detail == code && status.is(code == 5 ? Err::I2C_TIMEOUT : Err::I2C_ERROR));
    CHECK(failedWrite.adapter.snapshot().dataWrites == 1);
    failedWrite.checkRetired();
  }
}

void elapsedBudgetAndCleanup() {
  Fixture f;
  CHECK(f.read(100).is(Err::I2C_TIMEOUT) && f.wire.begins == 0);
  f.wire.lockUs = 139000;
  CHECK(f.read(139).is(Err::I2C_TIMEOUT) && f.wire.frames.empty() && !f.wire.locked);
  CHECK(f.write(139).is(Err::I2C_NOT_STARTED) && f.wire.frames.empty() && !f.wire.locked);
  f.wire.lockUs = 2000;
  CHECK(f.read(139).is(Err::I2C_TIMEOUT) && f.wire.frames.empty() && !f.wire.locked);
  f.wire.lockUs = 0;
  f.wire.stageUs = 20000;
  CHECK(f.read(150).is(Err::I2C_TIMEOUT) && f.wire.frames.empty() && !f.wire.locked);
  f.wire.stageUs = 0;
  CHECK(f.adapter.snapshot().pointerWrites == 0);
  f.wire.txCapacity = 0;
  f.wire.cleanupUs = 138000;
  CHECK(f.read(138).is(Err::I2C_TIMEOUT) && f.wire.frames.empty() && !f.wire.locked);
  f.wire.txCapacity = 3;
  f.wire.cleanupUs = 0;
  f.clock.us = UINT64_MAX - 5000;
  f.wire.lockUs = 10000;
  CHECK(f.read(148).ok() && f.wire.wireMs == 2);  // 138 ms remain after wrap

  f.wire.lockUs = 0;
  f.wire.dispatchUs = 138000;
  f.wire.received[1] = 0x55;
  CHECK(f.read(138).is(Err::I2C_TIMEOUT));
  CHECK(f.rx[1] == 0xFE && f.adapter.snapshot().reads == 2 && !f.wire.locked);
  f.checkRetired();

  Fixture late;
  late.wire.dispatchUs = 137000;
  late.wire.cleanupUs = 1000;
  late.wire.rxCount = 1;
  const auto lateShort = late.read(138);
  CHECK(lateShort.is(Err::I2C_TIMEOUT) && lateShort.detail == 1);
  late.checkRetired();

  Fixture timely;
  timely.wire.dispatchUs = 137000;
  CHECK(timely.read(138).ok());
}

void fractionalBudget() {
  // At the minimum grant even 1 us spent staging leaves too few whole SDK ticks.
  Fixture f;
  f.wire.lockUs = 1;
  CHECK(f.write(132).is(Err::I2C_NOT_STARTED));
  CHECK(f.read(138).is(Err::I2C_TIMEOUT));
  CHECK(f.wire.frames.empty() && f.wire.releasesWithoutIO == 2 && !f.wire.locked);
  CHECK(!f.adapter.snapshot().dataWrites && !f.adapter.snapshot().pointerWrites);
  f.wire.lockUs = 0;
  f.wire.stageUs = 999;
  CHECK(f.read(147).ok() && f.wire.wireMs == 2);  // 146.001 ms remain, not 147.
  f.wire.stageUs = 1000;
  CHECK(f.read(139).ok() && f.wire.wireMs == 2);
  f.wire.stageUs = 1001;
  CHECK(f.read(139).is(Err::I2C_TIMEOUT) && f.wire.frames.size() == 2);
  CHECK(!f.wire.locked && f.adapter.snapshot().reads == 2);

  // Finish just inside the deadline, then cross it during cleanup.
  Fixture edge;
  edge.wire.dispatchUs = 138999;
  CHECK(edge.read(139).ok());
  edge.wire.cleanupUs = 1;
  edge.wire.received[0] = 0x55;
  CHECK(edge.read(139).is(Err::I2C_TIMEOUT) && edge.rx[0] == 0x80);
  edge.checkRetired();

  Fixture lateWrite;
  lateWrite.wire.lockUs = 500;
  lateWrite.wire.dispatchUs = 132500;
  lateWrite.wire.code = 4;
  const auto status = lateWrite.write(133);
  CHECK(status.is(Err::I2C_TIMEOUT) && status.detail == 4);
  CHECK(lateWrite.adapter.snapshot().dataWrites == 1);
  lateWrite.checkRetired();

  Fixture huge;
  huge.wire.lockUs = std::uint64_t{UINT32_MAX} * 1000 - 138000;
  CHECK(huge.read(UINT32_MAX).ok() && huge.wire.wireMs == 2);
}

void registerPolicy() {
  using TMP11x::Model;
  Fixture f;
  for (auto model : {Model::TMP116, Model::TMP116N, Model::TMP117, Model::TMP117M, Model::TMP117N, Model::TMP119}) {
    CHECK(adapter_test::refusesProtectedFrames(f.config(model)));
  }
  CHECK(!f.wire.begins && f.wire.frames.empty());
  for (auto model : {Model::TMP116, Model::TMP116N, Model::TMP117, Model::TMP117M, Model::TMP117N, Model::TMP119}) {
    CHECK(adapter_test::mappedWords(f.config(model)));
  }
  CHECK(f.adapter.snapshot().dataWrites == 4 && f.adapter.snapshot().reads == 6);
  CHECK((f.wire.frames.back() == std::vector<std::uint8_t>{7, 0xFE, 0x80}));
  CHECK(!f.config(Model::UNSELECTED).i2cWrite);
}

void scratchFrames() {
  using TMP11x::Model;
  Fixture disabled;
  for (auto model : {Model::TMP116, Model::TMP116N, Model::TMP117, Model::TMP117M, Model::TMP117N, Model::TMP119}) {
    Fixture f({false, false, false, true});
    const auto c = f.config(model, 0x49);
    CHECK(adapter_test::refusesInvalidScratchFrames(c, disabled.config(model, 0x49)));
    CHECK(!f.wire.begins && !disabled.wire.begins);
    for (const std::uint8_t pointer : {5, 6, 7, 8}) {
      if (!adapter_test::scratchPointer(model, pointer)) continue;
      const std::uint8_t frame[]{pointer, 0xFE, 0x80};
      CHECK(c.i2cScratchWrite(0x49, frame, 3, 1000, c.i2cUser).ok());
      CHECK(f.wire.address == 0x49);
      CHECK((f.wire.frames.back() == std::vector<std::uint8_t>{pointer, 0xFE, 0x80}));
    }
    CHECK(f.adapter.snapshot().dataWrites == (model == Model::TMP116 || model == Model::TMP116N ? 4u : 3u));
  }
}

void sessionFrames() {
  using TMP11x::Model;
  Fixture disabled;
  const tmp11x_example::BusFrames program{false, false, false, false, true};
  Fixture::Adapter unknown(disabled.wire, disabled.clock, 100000, 0, program);
  CHECK(!unknown.freshSession(100000, 0));
  for (auto model : {Model::TMP116, Model::TMP116N, Model::TMP117, Model::TMP117M, Model::TMP117N, Model::TMP119}) {
    Fixture f(program, 100000);
    CHECK(f.adapter.snapshot().session == Fixture::session);
    CHECK(!f.adapter.freshSession(100000, 0x25));
    CHECK(f.adapter.freshSession(100000, Fixture::session));
    const auto c = f.config(model, 0x49);
    const std::uint8_t invalid[]{4, 0x80, 0};
    CHECK((!Fixture::Adapter::write<Model::UNSELECTED, tmp11x_example::WriteClass::SESSION>(
        c.i2cAddress, invalid, 3, 1000, c.i2cUser).ok()));
    CHECK(adapter_test::refusesInvalidSessionFrames(c, disabled.config(model, 0x49)));
    CHECK(!f.wire.begins && !disabled.wire.begins);
    CHECK(adapter_test::sessionFrames(c));
    CHECK(f.adapter.snapshot().dataWrites == 8);
    CHECK(!f.adapter.freshSession(100000, Fixture::session));
  }
}

void optionalFrames() {
  for (unsigned flags = 0; flags < 32; ++flags) {
    const tmp11x_example::BusFrames enabled{bool(flags & 1), bool(flags & 2), bool(flags & 4), bool(flags & 8), bool(flags & 16)};
    Fixture f(enabled);
    const auto& c = f.words;
    CHECK(bool(c.i2cScratchWrite) == enabled.scratchWrite);
    CHECK(bool(c.i2cSessionWrite) == enabled.sessionWrite);
    CHECK(bool(c.i2cGeneralCall) == enabled.generalCallReset);
    CHECK(bool(c.i2cReceive) == (enabled.alertResponse || enabled.retainedTemperature));
    CHECK(adapter_test::refusesProtectedFrames(c));
    const std::uint8_t reset = 6, bad = 5;
    const auto broadcast = Fixture::Adapter::generalCall;
    CHECK(broadcast(0, &bad, 1, 1000, &f.adapter).is(Err::I2C_NOT_STARTED));
    CHECK(broadcast(0x48, &reset, 1, 1000, &f.adapter).is(Err::I2C_NOT_STARTED));
    CHECK(broadcast(0, &reset, 2, 1000, &f.adapter).is(Err::I2C_NOT_STARTED));
    CHECK(broadcast(0, &reset, 1, 1, &f.adapter).is(Err::I2C_NOT_STARTED));
    CHECK(f.wire.frames.empty() && !f.wire.begins);
    CHECK(broadcast(0, &reset, 1, 1000, &f.adapter).ok() == enabled.generalCallReset);
    if (enabled.generalCallReset) {
      CHECK(!f.wire.address && f.wire.frames.size() == 1 && f.wire.frames[0] == std::vector<std::uint8_t>{6});
      CHECK(f.wire.wireMs == wireTiming::timeoutFor(1000, 400000, false));
    }

    std::size_t count = 9;
    const auto receive = c.i2cReceive ? c.i2cReceive : Fixture::Adapter::receive;
    auto read = [&](std::uint8_t a, std::size_t n, std::uint32_t ms = 1000) {
      return receive(a, f.rx.data(), n, count, ms, c.i2cUser);
    };
    CHECK(!read(0, 2).ok() && count == 0);
    CHECK(!read(0x49, 2).ok() && !read(0x48, 1).ok() && !read(0x0C, 2).ok());
    CHECK(!read(0x48, 2, 137).ok() && !read(0x0C, 1, 137).ok() && !f.wire.halCalls);
    f.wire.rxCount = 1;
    f.wire.received = {0x93, 0xFE};
    CHECK(read(0x0C, 1).ok() == enabled.alertResponse && count == unsigned(enabled.alertResponse));
    if (enabled.alertResponse) {
      CHECK(f.wire.address == 0x0C && f.wire.halLength == 1 && f.rx[0] == 0x93 && f.rx[1] == 0xB2);
      CHECK(f.wire.halBuffer != f.rx.data());
    }
    f.wire.rxCount = 2;
    CHECK(read(0x48, 2, 138).ok() == enabled.retainedTemperature);
    if (enabled.retainedTemperature) {
      CHECK(count == 2 && f.wire.address == 0x48 && f.wire.halLength == 2 && f.wire.wireMs == 2);
      CHECK(f.rx[0] == 0x93 && f.rx[1] == 0xFE && f.wire.halBuffer != f.rx.data());
    }
    const auto counts = f.adapter.snapshot();
    CHECK(counts.dataWrites == unsigned(enabled.generalCallReset) && counts.pointerWrites == 0);
    CHECK(counts.generalCalls == counts.dataWrites && counts.alertResponses == unsigned(enabled.alertResponse));
    const auto cli = tmp11x_cli::ObservationProfile::counters(counts, 0);
    CHECK(!cli.dataWrites && cli.reads == counts.retainedReads);
    CHECK(counts.retainedReads == unsigned(enabled.retainedTemperature));
    CHECK(counts.reads == unsigned(enabled.alertResponse) + unsigned(enabled.retainedTemperature));
    CHECK(f.wire.halCalls == counts.reads && f.wire.begins == counts.dataWrites);
  }
}

void receiveFailures() {
  for (auto error : {Err::I2C_ERROR, Err::I2C_TIMEOUT, Err::I2C_BUS, Err::BUSY}) {
    Fixture f({false, true, false});
    auto c = f.words;
    c.i2cTimeoutMs = 1000;
    c.nowMs = [](void*) { return 0u; };
    f.wire.rxCount = 0;
    f.wire.halResult = Status::Error(error, "Receive failure", 259);
    TMP11x::AlertResponse replies[1]{};
    const auto scan = TMP11x::scanAlertResponses(c, nullptr, 0, replies, 1);
    CHECK(scan.stop == TMP11x::AlertScanStop::INDETERMINATE && scan.callbackCount == 1);
    CHECK(!scan.responseCount && !scan.lastReceived && f.wire.halCalls == 1);
    CHECK(f.adapter.snapshot().alertResponses == 1 && !f.adapter.snapshot().retainedReads);
    if (error == Err::I2C_ERROR) {
      f.wire.rxCount = 2;
      CHECK(f.read().ok() && f.wire.begins == 1);
    } else f.checkRetired();
  }
  Fixture late({false, true, false});
  late.wire.dispatchUs = 138000;
  late.wire.rxCount = 1;
  std::size_t count = 0;
  CHECK(late.words.i2cReceive(0x0C, late.rx.data(), 1, count, 138, &late.adapter).is(Err::I2C_TIMEOUT));
  CHECK(count == 1 && late.rx[0] == 0x80);
  CHECK(late.adapter.snapshot().alertResponses == 1);
  late.checkRetired();

  constexpr tmp11x_cli::ObservationProfile profile{"Arduino", "esp32s3", "retained", 8, 100000};
  Fixture partial(profile.frames, profile.hz);
  const auto c = partial.config(TMP11x::Model::TMP117, 0x4B);
  CHECK(adapter_test::retainedOnly(c));
  CHECK(partial.wire.halCalls == 1 && partial.wire.address == 0x4B && !partial.wire.begins);
  partial.wire.rxCount = 1;
  CHECK(c.i2cReceive(0x4B, partial.rx.data(), 2, count, 1000, &partial.adapter)
            .is(Err::I2C_SHORT_TRANSFER));
  CHECK(count == 1 && partial.rx[0] == 0x80 && partial.rx[1] == 0xB2);
  CHECK(partial.adapter.snapshot().retainedReads == 2 && !partial.adapter.snapshot().pointerWrites);
  CHECK(partial.wire.halCalls == 2 && partial.wire.halLength == 2 && !partial.wire.begins);
  partial.checkRetired();

  Fixture timeout(profile.frames, profile.hz);
  timeout.wire.rxCount = 0;
  timeout.wire.halResult = Status::Error(Err::I2C_TIMEOUT, "Receive timeout", 263);
  const auto bound = timeout.config(TMP11x::Model::TMP117, 0x4B);
  CHECK(bound.i2cReceive(0x4B, timeout.rx.data(), 2, count, 1000, &timeout.adapter).is(Err::I2C_TIMEOUT));
  CHECK(count == 0 && timeout.wire.halCalls == 1 && timeout.adapter.snapshot().retainedReads == 1);
  CHECK(timeout.wire.halBuffer != timeout.rx.data());
  timeout.wire.halBuffer[0] = 0x55;
  timeout.wire.halBuffer[1] = 0xAA;
  CHECK(timeout.rx[0] == 0xA1 && timeout.rx[1] == 0xB2);
  timeout.checkRetired();

  Fixture staged({true, true, true});
  const std::uint8_t reset = 6;
  staged.wire.txCapacity = 0;
  CHECK(staged.words.i2cGeneralCall(0, &reset, 1, 1000, &staged.adapter).is(Err::I2C_NOT_STARTED));
  CHECK(staged.wire.nonStop && staged.wire.frames.empty());
  CHECK(!staged.adapter.snapshot().generalCalls);
  CHECK(staged.words.i2cReceive(0x48, staged.rx.data(), 2, count, 1000, &staged.adapter).ok());
  CHECK(count == 2 && staged.wire.halCalls == 1 && staged.wire.frames.empty());
  staged.wire.txCapacity = 3;
  staged.wire.code = 2;
  CHECK(staged.words.i2cGeneralCall(0, &reset, 1, 1000, &staged.adapter).is(Err::I2C_ERROR));
  CHECK(staged.adapter.snapshot().dataWrites == 1 && staged.adapter.snapshot().generalCalls == 1);
  CHECK(!staged.adapter.snapshot().alertResponses);
  staged.checkRetired();
}

void diagnosticAttemptsFromBoot() {
  Fixture f;
  auto config = f.words;
  config.i2cTimeoutMs = 1000;
  TMP11x::TMP11x primary, secondary;
  config.i2cAddress = 0x48;
  f.wire.received = {0xD1, 0x17};
  CHECK(observe(primary, config).status.ok());
  config = f.config(TMP11x::Model::TMP117, 0x49);
  config.i2cTimeoutMs = 1000;
  f.wire.rxCount = 1;
  CHECK(observe(secondary, config).status.is(Err::I2C_SHORT_TRANSFER));
  const auto counts = f.adapter.snapshot();
  CHECK(counts.session == Fixture::session);
  CHECK(counts.dataWrites == 0 && counts.pointerWrites == 4 && counts.reads == 4);
  CHECK(counts.otherTransfers == 0 && !counts.saturated && f.wire.frames.size() == 4);
  CHECK((f.wire.frames == std::vector<std::vector<std::uint8_t>>{{15}, {1}, {0}, {15}}));
  CHECK(primary.healthSnapshot().totalSuccess == 0 && secondary.healthSnapshot().totalFailures == 0);
}

void faultRetiresSharedController() {
  Fixture f({true, true, true});
  const auto& c = f.words;
  f.wire.rxCount = 0;
  f.wire.dispatchUs = 137999;
  f.wire.cleanupUs = 1;
  CHECK(f.read(138).is(Err::I2C_TIMEOUT));
  CHECK(!f.wire.locked && f.wire.tx.empty());

  // Model bytes arriving in the backend's own storage after the failure.
  // Neither a new address nor an optional frame may reuse that controller.
  f.wire.received = {0x12, 0x34};
  f.wire.rxCount = 2;
  f.wire.dispatchUs = f.wire.cleanupUs = 0;
  f.checkRetired();
  std::size_t count = 2;
  CHECK(c.i2cReceive(0x48, f.rx.data(), 2, count, 1000, c.i2cUser).is(Err::I2C_BUS) && count == 0);
  CHECK(c.i2cReceive(0x0C, f.rx.data(), 1, count, 1000, c.i2cUser).is(Err::I2C_BUS) && count == 0);
  const std::uint8_t reset = 6;
  CHECK(c.i2cGeneralCall(0, &reset, 1, 1000, c.i2cUser).is(Err::I2C_NOT_STARTED));
  CHECK(f.rx[0] == 0xA1 && f.rx[1] == 0xB2);
  CHECK(f.wire.frames.size() == 1 && !f.wire.halCalls);
  const auto counts = f.adapter.snapshot();
  CHECK(counts.reads == 1 && counts.pointerWrites == 1 && !counts.dataWrites);
  CHECK(!counts.generalCalls && !counts.alertResponses && !counts.retainedReads);
}

void checkBusBeforeDispatch() {
  Fixture read;
  read.clock.busyAtSample = 1;
  CHECK(read.read().is(Err::I2C_BUS));
  CHECK(read.rx[0] == 0xA1 && read.rx[1] == 0xB2);
  CHECK(read.wire.frames.empty() && read.wire.releasesWithoutIO == 1);
  CHECK(!read.adapter.snapshot().reads && !read.adapter.snapshot().pointerWrites);
  read.checkRetired();

  // Activity appeared between a successful read and a write at the other address.
  Fixture write;
  CHECK(write.read().ok());
  write.clock.busyAtSample = 3;
  CHECK(write.write().is(Err::I2C_NOT_STARTED));
  CHECK(write.wire.frames.size() == 1 && write.wire.releasesWithoutIO == 1);
  CHECK(!write.adapter.snapshot().dataWrites && write.adapter.snapshot().reads == 1);
  write.checkRetired();

  // A refused reset leaves zero counts but the controller is no longer
  // eligible for the PROGRAM owner, even if the next sample would be idle.
  Fixture reset({true, false, false, false, true}, 100000);
  const std::uint8_t command = 6;
  CHECK(reset.adapter.freshSession(100000, Fixture::session, true));
  reset.clock.busyAtSample = 1;
  CHECK(reset.words.i2cGeneralCall(0, &command, 1, 1000, &reset.adapter).is(Err::I2C_NOT_STARTED));
  CHECK(reset.wire.frames.empty() && reset.wire.releasesWithoutIO == 1 && !reset.wire.locked);
  CHECK(!reset.adapter.snapshot().generalCalls && !reset.adapter.snapshot().dataWrites);
  CHECK(!reset.adapter.freshSession(100000, Fixture::session, true));
  reset.checkRetired();

  Fixture alert({false, true, false});
  alert.wire.halResult = Status::Error(Err::I2C_ERROR, "Unclassified receive", 259);
  alert.wire.rxCount = 0;
  std::size_t count = 1;
  const auto receive = [&] {
    return alert.words.i2cReceive(0x0C, alert.rx.data(), 1, count, 1000, &alert.adapter);
  };
  CHECK(receive().is(Err::I2C_ERROR));
  alert.clock.busyAtSample = 3;
  CHECK(receive().is(Err::I2C_BUS) && !count);
  CHECK(alert.wire.halCalls == 1 && alert.adapter.snapshot().alertResponses == 1);
  alert.checkRetired();

  // Even a passive check can consume the last microsecond of admission slack.
  Fixture edge({false, false, true});
  edge.clock.sampleUs = 1;
  CHECK(edge.read(138).is(Err::I2C_TIMEOUT));
  CHECK(edge.write(132).is(Err::I2C_NOT_STARTED));
  CHECK(edge.words.i2cReceive(0x48, edge.rx.data(), 2, count, 138, &edge.adapter).is(Err::I2C_TIMEOUT));
  CHECK(edge.wire.frames.empty() && !edge.wire.halCalls && edge.wire.releasesWithoutIO == 2);
  CHECK(!edge.adapter.snapshot().reads && !edge.adapter.snapshot().dataWrites);
  CHECK(edge.read(139).ok());
}

void checkBusAfterDispatch() {
  Fixture read;
  read.clock.busyAtSample = 2;
  CHECK(read.read(137).is(Err::I2C_TIMEOUT) && read.clock.samples == 0);
  read.wire.txCapacity = 0;
  CHECK(read.write().is(Err::I2C_NOT_STARTED) && read.clock.samples == 0);
  read.wire.txCapacity = 3;
  CHECK(read.read().is(Err::I2C_BUS));
  CHECK(read.rx[0] == 0xA1 && read.rx[1] == 0xB2);
  read.checkRetired();
  CHECK(read.clock.samples == 2 && read.adapter.snapshot().reads == 1);

  Fixture write;
  write.clock.busyAtSample = 2;
  CHECK(write.write().is(Err::I2C_BUS) && write.adapter.snapshot().dataWrites == 1);
  write.checkRetired();

  Fixture failed;
  failed.clock.busyAtSample = 2;
  failed.wire.code = 2;
  const auto error = failed.write();
  CHECK(error.is(Err::I2C_ERROR) && error.detail == 2 && failed.clock.samples == 2);
  failed.checkRetired();

  Fixture late;
  late.wire.dispatchUs = 138998;
  late.clock.sampleUs = 1;
  CHECK(late.read(139).is(Err::I2C_TIMEOUT) && late.rx[0] == 0xA1);
  CHECK(late.clock.samples == 2 && late.adapter.snapshot().reads == 1);
  late.checkRetired();

  // An ambiguous empty alert scan can normally leave the bus available.
  // A busy controller or a line still held low disallows that exception.
  Fixture alert({false, true, false});
  alert.wire.halResult = Status::Error(Err::I2C_ERROR, "Unclassified receive", 259);
  alert.wire.rxCount = 0;
  alert.clock.busyAtSample = 2;
  std::size_t count = 1;
  const auto result = alert.words.i2cReceive(0x0C, alert.rx.data(), 1, count, 1000, &alert.adapter);
  CHECK(result.is(Err::I2C_BUS) && result.detail == 259 && !count);
  CHECK(alert.clock.samples == 2 && alert.adapter.snapshot().alertResponses == 1);
  alert.checkRetired();
}
}  // namespace

void testArduinoWire() {
  exclusiveStartup();
  timingEdges();
  slowClockAdmission();
  fractionalBudget();
  frameAndCounterCases();
  registerPolicy();
  scratchFrames();
  sessionFrames();
  optionalFrames();
  receiveFailures();
  shortAndErrorCases();
  elapsedBudgetAndCleanup();
  diagnosticAttemptsFromBoot();
  faultRetiresSharedController();
  checkBusBeforeDispatch();
  checkBusAfterDispatch();
}
