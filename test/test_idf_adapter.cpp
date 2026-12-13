#include "../examples/esp_idf/basic/main/Console.h"
#include "../examples/esp_idf/basic/main/IdfTransport.h"
#include "../examples/esp_idf/basic/main/Observation.h"

#include <array>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {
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
  std::vector<Frame> trace;

  std::uint64_t nowUs() {
    const auto now = clock;
    clock += clockStepUs;
    return now;
  }
  Status select(std::uint8_t addr, std::uint32_t, demo::Attempts& counts, Handle& dev) {
    ++selectCalls;
    if (addr != 0x48 && addr != 0x49) return Status::Error(Err::INVALID_CONFIG, "unknown route");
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
  Status write(Handle dev, const std::uint8_t* tx, int ms) {
    sdkTx = tx;
    trace.push_back({dev, tx[0], tx[1], tx[2], false});
    return result(ms);
  }
};

struct Fixture {
  Backend sdk;
  using Bus = demo::Transport<Backend>;
  Bus bus{sdk, timing::Chip::s3, 400000, 73};
  TMP11x::Config config(std::uint8_t address) {
    TMP11x::Config c{};
    c.model = TMP11x::Model::TMP117;
    c.i2cAddress = address;
    c.i2cTimeoutMs = 1000;
    c.i2cUser = &bus;
    c.i2cWrite = Bus::write;
    c.i2cWriteRead = Bus::writeRead;
    return c;
  }
};

void dispatchAndBudget() {
  Fixture f;
  std::uint8_t ptr = 0x0F;
  std::uint8_t rx[]{0xAA, 0x55};
  const auto read = [&](std::uint32_t ms) { return f.bus.writeRead(0x48, &ptr, 1, rx, 2, ms, &f.bus); };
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
  CHECK(f.bus.write(0x49, write, 3, 131, &f.bus).ok());
  CHECK(f.sdk.trace.size() == 2 && !f.sdk.trace.back().read && f.sdk.trace.back().address == 0x49);
  CHECK(f.sdk.trace.back().pointer == 2 && f.sdk.trace.back().msb == 0x12 && f.sdk.trace.back().lsb == 0x34);
  CHECK(f.sdk.sdkTx != write && f.sdk.lastTimeout == 2);
  const auto counts = f.bus.snapshot();
  CHECK(counts.session == 73 && counts.reads == 1 && counts.pointerWrites == 1 && counts.dataWrites == 1);
  CHECK(counts.muxWrites == 6 && !counts.saturated);
  write[0] = 4;
  CHECK(f.bus.write(0x49, write, 3, 1000, &f.bus).is(Err::INVALID_PARAM));
  CHECK(f.bus.write(0x00, write, 3, 1000, &f.bus).is(Err::INVALID_PARAM));
  CHECK(f.bus.writeRead(0x48, &ptr, 1, rx, 1, 1000, &f.bus).is(Err::INVALID_PARAM));
  CHECK(f.bus.writeRead(0x4A, &ptr, 1, rx, 2, 1000, &f.bus).is(Err::INVALID_CONFIG));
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
    const auto status = f.bus.writeRead(0x48, &ptr, 1, rx, 2, 200, &f.bus);
    CHECK(status.is(scenario == 1 ? Err::I2C_ERROR : Err::I2C_TIMEOUT));
    CHECK(status.detail == (scenario == 3 ? 0 : f.sdk.error));
    CHECK(f.sdk.sdkTx != &ptr && f.sdk.sdkRx != rx);
    // Simulate delayed backend access after failure. The following device call
    // must not reuse this staging or expose the caller's original buffers.
    f.sdk.sdkRx[1] = 0x42;
    ptr = 0x08;
    std::uint8_t write[]{1, 0x04, 0x00};
    CHECK(f.bus.write(0x49, write, 3, 1000, &f.bus).is(Err::I2C_NOT_STARTED));
    CHECK(f.bus.writeRead(0x48, &ptr, 1, rx, 2, 1000, &f.bus).is(Err::I2C_BUS));
    CHECK(*f.sdk.sdkTx == 1 && f.sdk.sdkRx[1] == 0x42 && rx[0] == 0xCA && rx[1] == 0xFE);
    CHECK(f.sdk.selectCalls == 1 && f.sdk.trace.size() == 1 && f.bus.snapshot().dataWrites == 0);
  }
  Fixture f;
  std::uint8_t write[]{3, 0xFE, 0x80};
  f.sdk.failOn = 1;
  CHECK(f.bus.write(0x48, write, 3, 1000, &f.bus).is(Err::I2C_ERROR));
  write[1] = 0;
  CHECK(f.sdk.sdkTx[1] == 0xFE && f.bus.snapshot().dataWrites == 1);
  CHECK(f.bus.write(0x48, write, 3, 1000, &f.bus).is(Err::I2C_NOT_STARTED) && f.sdk.trace.size() == 1);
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
    std::size_t requested{};
    int read(std::uint8_t*, std::size_t n) { requested = n; return result; }
    int write(const char*, std::size_t n) { requested = n; return result; }
  } port;
  demo::Console<Port> console(port);
  std::array<std::uint8_t, 100> bytes{};
  CHECK(console.readBytes(bytes.data(), bytes.size()) == 5 && port.requested == 64);
  char out[90]{};
  CHECK(console.writeBytes(out, sizeof(out)) == 5 && port.requested == 64);
  port.result = 0;
  CHECK(console.writeBytes(out, 8) == 0 && port.requested == 8);
  port.result = -1;
  CHECK(console.readBytes(bytes.data(), 3) == 0 && port.requested == 3);
  CHECK(console.writeBytes(nullptr, 90) == 0 && port.requested == 3);
}
}  // namespace

int main() {
  timeoutBoundaries();
  dispatchAndBudget();
  failureLifetime();
  fixedObservation();
  consolePackets();
}
