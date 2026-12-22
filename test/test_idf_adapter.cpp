#include "../examples/esp_idf/basic/main/Console.h"
#include "../examples/esp_idf/basic/main/IdfTransport.h"
#include "../examples/esp_idf/basic/main/Observation.h"
#include "../examples/common/ObservationProfile.h"
#include "support/AdapterRegisters.h"

#include <array>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {
constexpr tmp11x_cli::ObservationProfile reserved{"IDF", "esp32s3", "program", 8, 100000};
static_assert(!reserved.validFrames() && !reserved.frames.sessionWrite);
namespace demo = tmp11x_idf;
namespace timing = demo::timing;
using TMP11x::Err;
using TMP11x::Status;
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "line %d: %s\n", __LINE__, #expr); std::abort(); } } while (false)

void timeoutBoundaries() {
  constexpr auto s2 = timing::Chip::s2;
  constexpr auto s3 = timing::Chip::s3;
  CHECK(!timing::clockSupported(s2, 39062) && timing::clockSupported(s2, 39063));
  CHECK(!timing::clockSupported(s3, 999) && timing::clockSupported(s3, 1000));
  CHECK(timing::clockSupported(s3, 400000) && !timing::clockSupported(s3, 400001));
  constexpr auto p4 = timing::Chip::p4;
  CHECK(!timing::clockSupported(p4, 99999) && timing::clockSupported(p4, 100000));
  CHECK(!timing::clockSupported(p4, 100001));
  CHECK(timing::timeoutFor(250, p4, 100000, false) == 22);
  CHECK(timing::timeoutFor(135, p4, 100000, true) == 0);
  CHECK(timing::timeoutFor(136, p4, 100000, true) == 2);
  CHECK(timing::clipSdkMs(4294967) == 4294967 && timing::clipSdkMs(4294968) == 4294967);
  CHECK(timing::clipSdkMs(UINT64_MAX) == 4294967 && timing::clipSdkMs(0) == 0);
  CHECK(timing::ticks(0) == 0 && timing::ticks(1) == 1 && timing::ticks(2) == 2);
  CHECK(timing::ticks(4294967) == 4294967);
  // 103 ms of strict-> waits and 15 ms of configured reserves. At 400 kHz
  // the transfer fits the one usable millisecond of a two-tick call.
  CHECK(timing::timeoutFor(0, s2, 400000, true) == 0);
  CHECK(timing::timeoutFor(127, s2, 400000, true) == 0);
  CHECK(timing::timeoutFor(135, s2, 400000, true) == 0);
  CHECK(timing::timeoutFor(136, s2, 400000, true) == 2);
  CHECK(timing::timeoutFor(129, s2, 400000, false) == 0);
  CHECK(timing::timeoutFor(130, s2, 400000, false) == 2);
  // At 1 kHz, read takes up to 60,300 us and write up to 47,800 us.
  CHECK(timing::timeoutFor(675, s3, 1000, true) == 0);
  CHECK(timing::timeoutFor(676, s3, 1000, true) == 62);
  CHECK(timing::timeoutFor(411, s3, 1000, false) == 0);
  CHECK(timing::timeoutFor(412, s3, 1000, false) == 49);
  CHECK(timing::timeoutFor(UINT64_MAX, s3, 100000, true) == 4294967);
}

struct Frame { unsigned address, pointer, msb, lsb; bool read; };
struct Backend {
  using Handle = unsigned;
  std::uint64_t clock = UINT64_C(0xFFFFFFFE) * 1000;
  unsigned selectCalls{}, routeUs{}, dispatchUs{}, clockStepUs{};
  bool mux{}, wrongId{};
  int routeError{};
  int failOn = -1;
  int error = 259;  // Opaque native error; observed SDK INVALID_STATE covers several causes.
  int lastTimeout{};
  const std::uint8_t* sdkTx{};
  std::uint8_t* sdkRx{};
  std::size_t receivedBytes = 0;
  std::vector<Frame> trace;

  std::uint64_t nowUs() {
    const auto now = clock;
    clock += clockStepUs;
    return now;
  }
  Status select(std::uint8_t addr, std::uint32_t, demo::Attempts& counts, Handle& dev) {
    ++selectCalls;
    if (addr != 0x48 && addr != 0x49 && addr != 0x4B && addr != 0 && addr != 0x0C)
      return Status::Error(Err::INVALID_CONFIG, "unknown route");
    if (mux) counts.increment(counts.muxWrites);
    clock += routeUs;
    dev = addr;
    return demo::sdkStatus(routeError, 263);
  }
  Status result(int ms) {
    lastTimeout = ms;
    clock += dispatchUs;
    return demo::sdkStatus(static_cast<int>(trace.size()) == failOn ? error : 0, 263);
  }
  Status read(Handle dev, const std::uint8_t* ptr, std::uint8_t* word, int ms) {
    sdkTx = ptr;
    sdkRx = word;
    trace.push_back({dev, *ptr, 0, 0, true});
    if (*ptr == 0x0F) {
      word[0] = dev == 0x48 ? 0xD1 : 0x31;
      word[1] = wrongId ? 0x16 : 0x17;
    } else {
      word[0] = *ptr == 1 ? 0xA0 : 0xFF;
      word[1] = *ptr == 1 ? 0x20 : 0x80;
    }
    return result(ms);
  }
  Status receive(Handle dev, std::uint8_t* rx, std::size_t n, std::size_t& received, int ms) {
    CHECK((dev == 0x0C && n == 1) || ((dev == 0x48 || dev == 0x49 || dev == 0x4B) && n == 2));
    sdkRx = rx;
    trace.push_back({dev, 0xFF, 0, 0, true});
    received = receivedBytes;
    if (received) rx[0] = 0x91;
    if (received == 2) rx[1] = 0x80;
    return result(ms);
  }
  Status write(Handle dev, const std::uint8_t* tx, std::size_t len, int ms) {
    sdkTx = tx;
    if (dev == 0) {
      CHECK(len == 1 && tx[0] == 6);
      trace.push_back({dev, tx[0], 0, 0, false});
    } else {
      CHECK(len == 3);
      trace.push_back({dev, tx[0], tx[1], tx[2], false});
    }
    return result(ms);
  }
};

struct Fixture {
  Backend sdk;
  using Bus = demo::Transport<Backend>;
  Bus bus;
  explicit Fixture(tmp11x_example::BusFrames enabled = {}, std::uint32_t hz = 400000)
      : bus(sdk, timing::Chip::s3, hz, 73, enabled) {}
  TMP11x::Config config(std::uint8_t address, TMP11x::Model model = TMP11x::Model::TMP117) {
    TMP11x::Config c{};
    c.model = model;
    c.i2cAddress = address;
    c.i2cTimeoutMs = 1000;
    c.i2cUser = &bus;
    Bus::configure(c);
    return c;
  }
  const TMP11x::Config words = config(0x48);
};

void registerPolicy() {
  using TMP11x::Model;
  Fixture f;
  for (auto model : {Model::TMP116, Model::TMP116N, Model::TMP117, Model::TMP117M, Model::TMP117N, Model::TMP119}) {
    const auto c = f.config(0x48, model);
    const auto other = f.config(0x49, Model::TMP117);
    CHECK(adapter_test::refusesProtectedFrames(c) && adapter_test::refusesProtectedFrames(other));
  }
  CHECK(!f.sdk.selectCalls && f.sdk.trace.empty());
  for (auto model : {Model::TMP116, Model::TMP116N, Model::TMP117, Model::TMP117M, Model::TMP117N, Model::TMP119}) {
    CHECK(adapter_test::mappedWords(f.config(0x48, model)));
  }
  CHECK(f.bus.snapshot().dataWrites == 4 && f.bus.snapshot().reads == 6);
  const auto& last = f.sdk.trace.back();
  CHECK(!last.read && last.pointer == 7 && last.msb == 0xFE && last.lsb == 0x80);
}

void scratchFrames() {
  using TMP11x::Model;
  Fixture disabled;
  for (auto model : {Model::TMP116, Model::TMP116N, Model::TMP117, Model::TMP117M, Model::TMP117N, Model::TMP119}) {
    Fixture f({false, false, false, true});
    const auto c = f.config(0x49, model);
    CHECK(adapter_test::refusesInvalidScratchFrames(c, disabled.config(0x49, model)));
    CHECK(!f.sdk.selectCalls && !disabled.sdk.selectCalls);
    for (const std::uint8_t pointer : {5, 6, 7, 8}) {
      if (!adapter_test::scratchPointer(model, pointer)) continue;
      const std::uint8_t frame[]{pointer, 0xFE, 0x80};
      CHECK(c.i2cScratchWrite(0x49, frame, 3, 1000, c.i2cUser).ok());
      const auto& last = f.sdk.trace.back();
      CHECK(!last.read && last.address == 0x49 && last.pointer == pointer && last.msb == 0xFE && last.lsb == 0x80);
    }
    CHECK(f.bus.snapshot().dataWrites == (model == Model::TMP116 || model == Model::TMP116N ? 4u : 3u));
  }
}

void sessionFrames() {
  using TMP11x::Model;
  Fixture disabled;
  for (bool reset : {false, true}) {
    const tmp11x_example::BusFrames program{reset, false, false, false, true};
    Fixture::Bus zero(disabled.sdk, timing::Chip::s3, 100000, 0, program);
    CHECK(!zero.freshSession(100000, 0, reset));
    Fixture f(program, 100000);
    CHECK(f.bus.freshSession(100000, 73, reset));
    CHECK(!f.bus.freshSession(100000, 74, reset));
    CHECK(!f.bus.freshSession(100000, 73, !reset));
  }
  for (auto model : {Model::TMP116, Model::TMP116N, Model::TMP117, Model::TMP117M, Model::TMP117N, Model::TMP119}) {
    Fixture f({false, false, false, false, true});
    const auto c = f.config(0x49, model);
    const std::uint8_t invalid[]{4, 0x80, 0};
    CHECK((!Fixture::Bus::write<Model::UNSELECTED, tmp11x_example::WriteClass::SESSION>(
        c.i2cAddress, invalid, 3, 1000, c.i2cUser).ok()));
    CHECK(adapter_test::refusesInvalidSessionFrames(c, disabled.config(0x49, model)));
    CHECK(!f.sdk.selectCalls && !disabled.sdk.selectCalls);
    CHECK(adapter_test::sessionFrames(c));
    CHECK(f.bus.snapshot().dataWrites == 8);
  }
}

void bootSession() {
  for (std::uint64_t value : {UINT64_C(0), UINT64_C(0x1234567800000025)}) {
    std::uint64_t session = 123;
    unsigned calls = 0;
    const bool ready = demo::startSession(session, [&](void* out, std::size_t size) {
      CHECK(++calls == 1 && size == sizeof(value));
      *static_cast<std::uint64_t*>(out) = value;
    });
    CHECK(calls == 1 && ready == (value != 0) && session == value);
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
    const auto receive = c.i2cReceive ? c.i2cReceive : Fixture::Bus::receive;
    const auto broadcast = Fixture::Bus::generalCall;
    const std::uint8_t reset = 6, bad = 5;
    std::uint8_t rx[]{0, 0};
    std::size_t count = 9;
    CHECK(broadcast(0, &bad, 1, 1000, &f.bus).is(Err::I2C_NOT_STARTED));
    CHECK(broadcast(0x0C, &reset, 1, 1000, &f.bus).is(Err::I2C_NOT_STARTED));
    CHECK(broadcast(0, &reset, 1, 129, &f.bus).is(Err::I2C_NOT_STARTED));
    CHECK(!receive(0x49, rx, 2, count, 1000, &f.bus).ok() && count == 0);
    CHECK(!receive(0x0C, rx, 2, count, 1000, &f.bus).ok());
    CHECK(!receive(0x48, rx, 1, count, 1000, &f.bus).ok());
    CHECK(!receive(0x0C, rx, 1, count, 135, &f.bus).ok());
    CHECK(!f.sdk.selectCalls && f.sdk.trace.empty());
    CHECK(broadcast(0, &reset, 1, 130, &f.bus).ok() == enabled.generalCallReset);
    if (enabled.generalCallReset) CHECK(f.sdk.lastTimeout == 2 && f.sdk.sdkTx != &reset);
    f.sdk.receivedBytes = 1;
    CHECK(receive(0x0C, rx, 1, count, 136, &f.bus).ok() == enabled.alertResponse);
    if (enabled.alertResponse) CHECK(count == 1 && rx[0] == 0x91 && rx[1] == 0 && f.sdk.sdkRx != rx);
    f.sdk.receivedBytes = 2;
    CHECK(receive(0x48, rx, 2, count, 136, &f.bus).ok() == enabled.retainedTemperature);
    if (enabled.retainedTemperature) CHECK(count == 2 && rx[1] == 0x80 && f.sdk.lastTimeout == 2);
    const auto counts = f.bus.snapshot();
    CHECK(counts.dataWrites == unsigned(enabled.generalCallReset) && counts.pointerWrites == 0);
    CHECK(counts.generalCalls == counts.dataWrites && counts.alertResponses == unsigned(enabled.alertResponse));
    const auto cli = tmp11x_cli::ObservationProfile::counters(counts, counts.muxWrites);
    CHECK(!cli.dataWrites && cli.reads == counts.retainedReads);
    CHECK(counts.retainedReads == unsigned(enabled.retainedTemperature));
    CHECK(counts.reads == unsigned(enabled.alertResponse) + unsigned(enabled.retainedTemperature));
    CHECK(f.sdk.selectCalls == counts.reads + counts.dataWrites && f.sdk.trace.size() == f.sdk.selectCalls);
  }
}

void receiveFailures() {
  for (unsigned scenario = 0; scenario < 4; ++scenario) {
    Fixture f({false, true, true});
    auto c = f.words;
    c.nowMs = [](void*) { return 0u; };
    f.sdk.failOn = scenario == 3 ? -1 : 1;
    f.sdk.error = scenario == 2 ? 263 : 259;
    f.sdk.dispatchUs = scenario == 3 ? 1000000 : 0;
    f.sdk.receivedBytes = scenario & 1;
    TMP11x::AlertResponse replies[1]{};
    const auto scan = TMP11x::scanAlertResponses(c, nullptr, 0, replies, 1);
    CHECK(scan.stop == TMP11x::AlertScanStop::INDETERMINATE && scan.callbackCount == 1);
    CHECK(f.bus.snapshot().alertResponses == 1 && !f.bus.snapshot().retainedReads);
    CHECK(scan.responseCount == f.sdk.receivedBytes && scan.lastReceived == f.sdk.receivedBytes);
    if (scan.responseCount) CHECK(replies[0].raw == 0x91);
    CHECK(f.bus.retired() == (scenario >= 2));
    const auto alertByte = f.sdk.sdkRx;
    std::uint8_t ptr = 15, word[2]{};
    const auto read = c.i2cWriteRead(0x48, &ptr, 1, word, 2, 1000, c.i2cUser);
    if (scenario < 2) CHECK(read.ok() && alertByte != f.sdk.sdkRx && word[1] == 0x17);
    else CHECK(read.is(Err::I2C_BUS) && f.sdk.trace.size() == 1);
  }
  constexpr tmp11x_cli::ObservationProfile profile{"IDF", "esp32s3", "retained", 8, 100000};
  Fixture f(profile.frames, profile.hz);
  const auto c = f.config(0x4B);
  f.sdk.receivedBytes = 2;
  CHECK(adapter_test::retainedOnly(c));
  CHECK(f.sdk.selectCalls == 1 && f.sdk.trace.size() == 1 && f.sdk.trace.front().address == 0x4B);
  std::uint8_t rx[2]{};
  std::size_t count{};
  f.sdk.receivedBytes = 1;
  CHECK(c.i2cReceive(0x4B, rx, 2, count, 1000, &f.bus).is(Err::I2C_SHORT_TRANSFER));
  CHECK(count == 1 && rx[0] == 0x91 && f.bus.retired());
  CHECK(f.bus.snapshot().retainedReads == 2 && !f.bus.snapshot().pointerWrites);
  CHECK(f.sdk.trace.size() == 2 && f.sdk.trace.back().address == 0x4B);

  Fixture timeout(profile.frames, profile.hz);
  timeout.sdk.failOn = 1;
  timeout.sdk.error = 263;
  const auto bound = timeout.config(0x4B);
  CHECK(bound.i2cReceive(0x4B, rx, 2, count, 1000, &timeout.bus).is(Err::I2C_TIMEOUT));
  CHECK(count == 0 && timeout.bus.retired() && timeout.bus.snapshot().retainedReads == 1);
  CHECK(timeout.sdk.trace.size() == 1 && !timeout.bus.snapshot().pointerWrites);
}

void dispatchAndBudget() {
  Fixture resetBus({true});
  const std::uint8_t reset = 6;
  const auto broadcast = [&]() { return resetBus.words.i2cGeneralCall(0, &reset, 1, 1000, &resetBus.bus); };
  resetBus.sdk.routeError = 259;
  CHECK(broadcast().is(Err::I2C_NOT_STARTED) && !resetBus.bus.snapshot().generalCalls);
  resetBus.sdk.routeError = 0;
  resetBus.sdk.failOn = 1;
  CHECK(broadcast().is(Err::I2C_ERROR) && resetBus.bus.retired());
  CHECK(broadcast().is(Err::I2C_NOT_STARTED) && resetBus.bus.snapshot().generalCalls == 1);
  CHECK(resetBus.bus.snapshot().dataWrites == 1 && resetBus.sdk.trace.size() == 1);

  Fixture f;
  std::uint8_t ptr = 0x0F;
  std::uint8_t rx[]{0xAA, 0x55};
  const auto read = [&](std::uint32_t ms) { return f.words.i2cWriteRead(0x48, &ptr, 1, rx, 2, ms, &f.bus); };
  CHECK(read(135).is(Err::I2C_TIMEOUT) && f.sdk.selectCalls == 0);
  f.sdk.clockStepUs = 1;
  CHECK(read(136).is(Err::I2C_TIMEOUT) && f.sdk.selectCalls == 0);
  f.sdk.clockStepUs = 0;
  f.sdk.mux = true;
  f.sdk.routeUs = 1;  // Even a fractional millisecond consumes the 136-ms boundary.
  CHECK(read(136).is(Err::I2C_TIMEOUT));
  CHECK(f.bus.snapshot().muxWrites == 1 && f.sdk.trace.empty());
  f.sdk.routeError = 259;
  f.sdk.routeUs = 135999;  // A failed route returns one microsecond before expiry.
  const auto onTimeRoute = read(136);
  CHECK(onTimeRoute.is(Err::I2C_ERROR) && onTimeRoute.detail == 259 && f.sdk.trace.empty());
  f.sdk.routeUs = 136000;
  const auto lateRoute = read(136);
  CHECK(lateRoute.is(Err::I2C_TIMEOUT) && lateRoute.detail == 259 && f.sdk.trace.empty());
  f.sdk.routeError = 0;
  f.sdk.routeUs = 200000;
  CHECK(read(136).is(Err::I2C_TIMEOUT) && f.sdk.trace.empty());
  f.sdk.routeUs = 1000;
  CHECK(read(137).ok() && f.sdk.lastTimeout == 2);
  CHECK(rx[0] == 0xD1 && rx[1] == 0x17 && f.sdk.sdkRx != rx && f.sdk.sdkTx != &ptr);
  std::uint8_t write[]{2, 0x12, 0x34};
  CHECK(f.config(0x49).i2cWrite(0x49, write, 3, 131, &f.bus).ok());
  CHECK(f.sdk.trace.size() == 2 && !f.sdk.trace.back().read && f.sdk.trace.back().address == 0x49);
  CHECK(f.sdk.trace.back().pointer == 2 && f.sdk.trace.back().msb == 0x12 && f.sdk.trace.back().lsb == 0x34);
  CHECK(f.sdk.sdkTx != write && f.sdk.lastTimeout == 2);
  const auto counts = f.bus.snapshot();
  CHECK(counts.session == 73 && counts.reads == 1 && counts.pointerWrites == 1 && counts.dataWrites == 1);
  CHECK(counts.muxWrites == 6 && !counts.saturated);
  write[0] = 4;
  CHECK(f.config(0x49).i2cWrite(0x49, write, 3, 1000, &f.bus).is(Err::INVALID_PARAM));
  CHECK(f.words.i2cWrite(0x00, write, 3, 1000, &f.bus).is(Err::INVALID_PARAM));
  CHECK(f.words.i2cWriteRead(0x48, &ptr, 1, rx, 1, 1000, &f.bus).is(Err::INVALID_PARAM));
  CHECK(f.words.i2cWriteRead(0x4A, &ptr, 1, rx, 2, 1000, &f.bus).is(Err::INVALID_CONFIG));
  CHECK(f.sdk.trace.size() == 2 && f.bus.snapshot().muxWrites == 6);
  demo::Attempts full{};
  full.reads = UINT32_MAX - 1;
  full.increment(full.reads);
  full.increment(full.reads);
  CHECK(full.saturated && full.reads == UINT32_MAX);
}

void failureLifetime() {
  for (int scenario = 0; scenario < 4; ++scenario) {
    Fixture f;
    f.sdk.failOn = scenario == 3 ? -1 : 1;
    f.sdk.error = scenario == 0 ? 263 : 259;
    f.sdk.dispatchUs = scenario >= 2 ? 200000 : 1000;
    std::uint8_t ptr = 1, rx[] = {0xCA, 0xFE};
    const auto status = f.words.i2cWriteRead(0x48, &ptr, 1, rx, 2, 200, &f.bus);
    CHECK(status.is(scenario == 1 ? Err::I2C_ERROR : Err::I2C_TIMEOUT));
    CHECK(status.detail == (scenario == 3 ? 0 : f.sdk.error));
    CHECK(f.sdk.sdkTx != &ptr && f.sdk.sdkRx != rx);
    // Simulate delayed backend access after failure. The following device call
    // must not reuse this staging or expose the caller's original buffers.
    f.sdk.sdkRx[1] = 0x42;
    ptr = 0x08;
    std::uint8_t write[]{1, 0x04, 0x00};
    CHECK(f.config(0x49).i2cWrite(0x49, write, 3, 1000, &f.bus).is(Err::I2C_NOT_STARTED));
    CHECK(f.words.i2cWriteRead(0x48, &ptr, 1, rx, 2, 1000, &f.bus).is(Err::I2C_BUS));
    CHECK(*f.sdk.sdkTx == 1 && f.sdk.sdkRx[1] == 0x42 && rx[0] == 0xCA && rx[1] == 0xFE);
    CHECK(f.sdk.selectCalls == 1 && f.sdk.trace.size() == 1 && f.bus.snapshot().dataWrites == 0);
  }
  Fixture f;
  std::uint8_t write[]{3, 0xFE, 0x80};
  f.sdk.failOn = 1;
  CHECK(f.words.i2cWrite(0x48, write, 3, 1000, &f.bus).is(Err::I2C_ERROR));
  write[1] = 0;
  CHECK(f.sdk.sdkTx[1] == 0xFE && f.bus.snapshot().dataWrites == 1);
  CHECK(f.words.i2cWrite(0x48, write, 3, 1000, &f.bus).is(Err::I2C_NOT_STARTED) && f.sdk.trace.size() == 1);
}

void fixedObservation() {
  Fixture f;
  demo::Observation a, b;
  a.bind(f.config(0x48));
  b.bind(f.config(0x49));
  CHECK(f.sdk.trace.empty());
  for (unsigned step = 0; step < 3; ++step) {
    a.poll();
    b.poll();
    CHECK(f.sdk.trace.size() == (step + 1) * 2);
    const unsigned ptr[] = {15, 1, 0};
    CHECK(f.sdk.trace[step * 2].address == 0x48 && f.sdk.trace[step * 2 + 1].address == 0x49);
    CHECK(f.sdk.trace[step * 2].pointer == ptr[step] && f.sdk.trace[step * 2 + 1].pointer == ptr[step]);
  }
  a.poll();
  CHECK(a.done && b.done && a.status.ok() && b.status.ok() && f.sdk.trace.size() == 6);
  CHECK(a.identity.raw == 0xD117 && b.identity.raw == 0x3117);
  CHECK(a.config && a.config->readClearMask == 0xE000 && a.temperature && a.temperature->signedCounts() == -128);
  CHECK(!a.temperature->startupReady && a.temperature->readClearMask == 0x2000);
  CHECK(f.bus.snapshot().reads == 6 && f.bus.snapshot().pointerWrites == 6 && f.bus.snapshot().dataWrites == 0);
  CHECK(a.sensor.healthSnapshot().totalSuccess == 0 && b.sensor.healthSnapshot().totalSuccess == 0);

  Fixture g;
  demo::Observation bad;
  g.sdk.wrongId = true;
  bad.bind(g.config(0x48));
  bad.poll();
  bad.poll();
  CHECK(bad.done && bad.status.is(Err::IDENTITY_MISMATCH) && !bad.config && g.sdk.trace.size() == 1);
  Fixture h;
  demo::Observation partial;
  h.sdk.failOn = 3;
  partial.bind(h.config(0x49));
  for (unsigned i = 0; i < 4; ++i) partial.poll();
  CHECK(partial.done && partial.step == demo::Observation::Step::temperature);
  CHECK(partial.status.is(Err::I2C_ERROR) && partial.config && !partial.temperature);
  CHECK(h.bus.snapshot().pointerWrites == 3 && h.bus.snapshot().dataWrites == 0);
}

void consolePackets() {
  struct Port {
    int result = 5;
    std::size_t requested{}, queued{};
    std::size_t available() const { return queued; }
    int read(std::uint8_t*, std::size_t n) { requested = n; return result; }
    int write(const char*, std::size_t n) { requested = n; return result; }
  } port;
  demo::Console<Port> console(port);
  std::array<std::uint8_t, 100> bytes{};
  CHECK(console.readBytes(bytes.data(), bytes.size()) == 5 && port.requested == 64);
  demo::Console<Port, true> s3(port);
  port.queued = 443;
  CHECK(s3.readBytes(bytes.data(), bytes.size()) == 5);
  port.queued = 444;
  CHECK(s3.readBytes(bytes.data(), bytes.size()) == SIZE_MAX);
  CHECK(console.readBytes(bytes.data(), bytes.size()) == 5);  // S2 uses ROM CDC.
  char out[90]{};
  CHECK(console.writeBytes(out, sizeof(out)) == 5 && port.requested == 64);
  port.result = 0;
  CHECK(console.writeBytes(out, 8) == 0 && port.requested == 8);
  port.result = -1;
  CHECK(console.readBytes(bytes.data(), 3) == SIZE_MAX && port.requested == 3);
  CHECK(console.writeBytes(out, 3) == SIZE_MAX && port.requested == 3);
  CHECK(console.writeBytes(nullptr, 90) == 0 && port.requested == 3);
}
}  // namespace

int main() {
  timeoutBoundaries();
  registerPolicy();
  scratchFrames();
  bootSession();
  sessionFrames();
  optionalFrames();
  receiveFailures();
  dispatchAndBudget();
  failureLifetime();
  fixedObservation();
  consolePackets();
}
