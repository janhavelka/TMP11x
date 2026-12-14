#include "Operations.h"
#include "Programming.h"
#include "DeviceEvidence.h"
#include "support/FakeTmp11xDevice.h"

#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <limits>
#include <new>

namespace {
unsigned allocations = 0;
void* allocate(std::size_t size) {
  ++allocations;
  if (void* memory = std::malloc(size ? size : 1)) return memory;
  throw std::bad_alloc{};
}
}  // namespace

void* operator new(std::size_t size) { return allocate(size); }
void* operator new[](std::size_t size) { return allocate(size); }
void operator delete(void* p) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t) noexcept { std::free(p); }

namespace TMP11x::detail {
struct OperationTestAccess {
  // Reach the final issuance without burning through 2^32 admissions.
  static void leaveOneSerial(TMP11x& device) {
    device._lastSerial = std::numeric_limits<std::uint32_t>::max() - 1;
  }
  static bool ownsTrigger(const TMP11x& device) {
    return device._live.trigger == OwnedTrigger::CONFIRMED;
  }
};
}  // namespace TMP11x::detail

namespace {
using namespace ::TMP11x;
using namespace ::TMP11x::test;
using Device = ::TMP11x::TMP11x;
using Step = Status (*)(Device&, std::uint32_t);

#define CHECK(condition) do { if (!(condition)) {                            \
  std::fprintf(stderr, "%s:%d: %s\n", __func__, __LINE__, #condition);        \
  std::exit(EXIT_FAILURE);                                                   \
} } while (false)

constexpr auto pending = Status::Error(Err::IN_PROGRESS, "More steps");
Status finishLocally(Device&, std::uint32_t) { return Status::Ok(); }

struct Fixture {
  explicit Fixture(Model model = Model::TMP117) : chip(model) {
    config.model = model;
    config.i2cAddress = 0x48;
    config.i2cUser = this;
    config.i2cWrite = [](std::uint8_t addr, const std::uint8_t* tx, std::size_t len,
                         std::uint32_t grant, void* user) {
      auto& f = *static_cast<Fixture*>(user);
      const auto status = FakeTmp11xBus::write(addr, tx, len, grant, &f.bus);
      f.tick += f.callbackMs;
      return status;
    };
    config.i2cWriteRead = [](std::uint8_t addr, const std::uint8_t* tx, std::size_t len,
                             std::uint8_t* rx, std::size_t n, std::uint32_t grant, void* user) {
      auto& f = *static_cast<Fixture*>(user);
      const auto status = FakeTmp11xBus::writeRead(addr, tx, len, rx, n, grant, &f.bus);
      f.tick += f.callbackMs;
      return status;
    };
    config.nowMs = now;
    config.timeUser = this;
    config.gpioUser = this;
    config.readAlertPin = [](bool& high, void* user) {
      ++static_cast<Fixture*>(user)->pinReads;
      high = true;
      return Status::Ok();
    };
    chip.words[0x0F] = model == Model::TMP116 || model == Model::TMP116N ? 0x1116 : 0x0117;
    CHECK(bus.attach(config.i2cAddress, chip));
  }

  static std::uint32_t now(void* user) {
    auto& f = *static_cast<Fixture*>(user);
    ++f.clockCalls;
    if (f.advanceClock) ++f.tick;
    return f.tick;
  }
  static Fixture& owner(Device& device) {
    return *static_cast<Fixture*>(detail::RegisterTransport::tracked(device).binding.timeUser);
  }
  void begin() {
    advanceClock = true;
    CHECK(device.begin(config).ok());
    advanceClock = false;
    bus.trace.clear();
  }
  OperationToken admit(Step step = finishLocally, std::uint32_t timeout = 1000,
                       OperationKind kind = OperationKind::INITIALIZE) {
    OperationToken token{};
    CHECK(detail::Operations{device}.admit(kind, ReadKind::LATEST, config, timeout, step, token).inProgress());
    return token;
  }
  OperationResult take(OperationToken token) {
    OperationResult result;
    CHECK(device.takeResult(token, result).ok());
    CHECK(result.token == token);
    return result;
  }

  Device device;
  FakeTmp11xDevice chip;
  FakeTmp11xBus bus;
  Config config;
  std::uint32_t tick = 10;
  unsigned clockCalls = 0;
  unsigned pinReads = 0;
  unsigned dispatches = 0;
  std::uint32_t callbackMs = 0;
  bool advanceClock = false;
};

void admissionPreservesBinding() {
  Fixture f{Model::TMP116}, other;
  OperationToken token{&other.device, 999};
  const auto sentinel = token;
  CHECK(f.device.startInitialize(99, 10, token).is(Err::NOT_BOUND));
  CHECK(f.device.startRecover(99, 10, token).is(Err::NOT_BOUND));
  CHECK(f.device.startConfigure(f.config, 99, 10, token).is(Err::NOT_BOUND));
  for (auto read : {ReadKind::LATEST, ReadKind::CONTINUOUS_FRESH, ReadKind::ONE_SHOT}) {
    CHECK(f.device.startRead(read, 99, 10, token).is(Err::NOT_BOUND));
  }
  CHECK(f.device.bind(f.config).ok());
  for (auto read : {ReadKind::LATEST, ReadKind::CONTINUOUS_FRESH, ReadKind::ONE_SHOT}) {
    CHECK(f.device.startRead(read, 99, 10, token).is(Err::NOT_INITIALIZED));
  }
  CHECK(token == sentinel && f.device.getOperationSnapshot().state == OperationState::FREE);
  CHECK(f.bus.trace.empty());
  detail::Operations ops{f.device};
  auto reject = [&](OperationKind kind, ReadKind read, const Config& candidate, std::uint32_t timeout,
                    Err expected) {
    Status status;
    switch (kind) {
      case OperationKind::INITIALIZE: status = f.device.startInitialize(99, timeout, token); break;
      case OperationKind::CONFIGURE: status = f.device.startConfigure(candidate, 99, timeout, token); break;
      case OperationKind::RECOVER: status = f.device.startRecover(99, timeout, token); break;
      case OperationKind::READ: status = f.device.startRead(read, 99, timeout, token); break;
      case OperationKind::ADOPT: status = f.device.startAdopt(candidate.settings, 99, timeout, token); break;
      case OperationKind::PROGRAM: {
        detail::ProgramRequest request;
        request.settings = candidate.settings;
        request.fields = static_cast<std::uint8_t>(SettingsField::HIGH_LIMIT);
        status = detail::ProgramSteps::admit(f.device, request, timeout, token);
        break;
      }
    }
    CHECK(status.is(expected));
    CHECK(token == sentinel && f.device.getOperationSnapshot().state == OperationState::FREE);
    CHECK(f.bus.trace.empty());
  };
  const auto latest = ReadKind::LATEST;
  const auto configure = OperationKind::CONFIGURE;
  const auto read = OperationKind::READ;
  reject(read, latest, f.config, 100, Err::NOT_INITIALIZED);
  reject(configure, latest, f.config, 100, Err::NOT_INITIALIZED);
  reject(read, static_cast<ReadKind>(77), f.config, 100, Err::INVALID_PARAM);
  f.config.i2cSessionWrite = f.config.i2cWrite;
  f.config.nowMs = nullptr;
  CHECK(f.device.bind(f.config).ok());
  reject(OperationKind::INITIALIZE, latest, f.config, 100, Err::CLOCK_REQUIRED);
  reject(OperationKind::ADOPT, latest, f.config, 100, Err::CLOCK_REQUIRED);
  reject(OperationKind::PROGRAM, latest, f.config, 100, Err::CLOCK_REQUIRED);
  reject(read, latest, f.config, 100, Err::CLOCK_REQUIRED);
  f.config.nowMs = Fixture::now;
  f.config.clockResolutionMs = 10;
  CHECK(f.device.bind(f.config).ok());
  for (auto timeout : {0u, 9u, 0x80000000u}) {
    reject(OperationKind::INITIALIZE, latest, f.config, timeout, Err::INVALID_PARAM);
    reject(OperationKind::ADOPT, latest, f.config, timeout, Err::INVALID_PARAM);
    reject(OperationKind::PROGRAM, latest, f.config, timeout, Err::INVALID_PARAM);
    reject(read, latest, f.config, timeout, Err::INVALID_PARAM);
  }
  f.config.clockResolutionMs = 1;
  f.begin();
  reject(OperationKind::ADOPT, latest, f.config, 100, Err::INVALID_CONFIG);
  using Change = void (*)(Config&, Fixture&);
  const Change changes[]{
      [](Config& c, Fixture&) { c.model = Model::TMP119; },
      [](Config& c, Fixture&) { ++c.i2cAddress; },
      [](Config& c, Fixture&) { c.i2cSessionWrite = nullptr; },
      [](Config& c, Fixture&) { c.i2cWrite = FakeTmp11xBus::write; },
      [](Config& c, Fixture&) { c.i2cWriteRead = FakeTmp11xBus::writeRead; },
      [](Config& c, Fixture& o) { c.i2cUser = &o; },
      [](Config& c, Fixture&) { ++c.i2cTimeoutMs; },
      [](Config& c, Fixture&) { ++c.operationTimeoutMs; },
      [](Config& c, Fixture&) { c.nowMs = [](void* user) { return Fixture::now(user); }; },
      [](Config& c, Fixture& o) { c.timeUser = &o; },
      [](Config& c, Fixture&) { ++c.clockResolutionMs; },
      [](Config& c, Fixture&) { c.readAlertPin = nullptr; },
      [](Config& c, Fixture& o) { c.gpioUser = &o; },
      [](Config& c, Fixture&) { ++c.offlineThreshold; }};
  for (auto change : changes) {
    auto candidate = f.config;
    candidate.settings.mode = Mode::SHUTDOWN;
    change(candidate, other);
    reject(configure, latest, candidate, 100, Err::INVALID_CONFIG);
    for (auto kind : {OperationKind::INITIALIZE, OperationKind::RECOVER}) {
      CHECK(ops.admit(kind, latest, candidate, 100, finishLocally, token).is(Err::INVALID_CONFIG));
      CHECK(token == sentinel && f.bus.trace.empty());
    }
    CHECK(f.device.desiredSettings().mode == Mode::CONTINUOUS && other.bus.trace.empty());
  }
  auto candidate = f.config;
  candidate.settings.alertMode = AlertMode::THERM;
  candidate.settings.limits = {1, 0};
  reject(configure, latest, candidate, 100, Err::INVALID_CONFIG);
  candidate = f.config;
  candidate.settings.managedOffsetCounts = 0;
  reject(configure, latest, candidate, 100, Err::UNSUPPORTED);
  reject(read, ReadKind::ONE_SHOT, f.config, 100, Err::INVALID_CONFIG);
  candidate.settings.managedOffsetCounts.reset();
  candidate.settings.mode = Mode::SHUTDOWN;
  CHECK(f.device.startConfigure(candidate, 99, 100, token).inProgress());
  CHECK(token.issuer == &f.device && token.serial == 1);
  candidate.settings.mode = Mode::CONTINUOUS;
  CHECK(ops.staged().mode == Mode::SHUTDOWN && f.device.desiredSettings().mode == Mode::CONTINUOUS);
  CHECK(f.device.cancel().is(Err::CANCELLED));
  CHECK(f.take(token).status.is(Err::CANCELLED));
  CHECK(f.device.desiredSettings().mode == Mode::CONTINUOUS && f.bus.trace.empty());
  // A real verification read establishes dirty trust independently of the job machinery.
  ++f.chip.words[3];
  CHECK(f.device.verifyConfiguration().is(Err::CONFIG_MISMATCH));
  f.bus.trace.clear();
  token = sentinel;
  reject(configure, latest, f.config, 100, Err::CONFIG_DIRTY);
  reject(OperationKind::ADOPT, latest, f.config, 100, Err::CONFIG_DIRTY);
  reject(read, ReadKind::CONTINUOUS_FRESH, f.config, 100, Err::CONFIG_DIRTY);
  CHECK(f.device.startRead(latest, 0, 100, token).inProgress());
  CHECK(token.serial == 2 && f.device.cancel().is(Err::CANCELLED));
  CHECK(f.take(token).status.is(Err::CANCELLED));
  candidate.settings.mode = Mode::SHUTDOWN;
  for (auto kind : {OperationKind::INITIALIZE, OperationKind::RECOVER}) {
    CHECK(ops.admit(kind, latest, candidate, 100, finishLocally, token).inProgress());
    CHECK(ops.staged().mode == Mode::CONTINUOUS && f.device.desiredSettings().mode == Mode::CONTINUOUS);
    CHECK(f.device.cancel().is(Err::CANCELLED) && f.take(token).kind == kind);
  }
  CHECK(f.bus.trace.empty());
  // The read-only guard diagnostic can also establish EUN on a free device.
  f.chip.words[4] = 0x8000;
  RegisterObservation word{};
  CHECK(f.device.readRegister(4, word).ok());
  f.bus.trace.clear();
  token = sentinel;
  reject(OperationKind::RECOVER, latest, f.config, 100, Err::EEPROM_UNSAFE);
}

void occupiedInstanceRejectsLiveCalls(OperationKind kind) {
  Fixture f{Model::TMP116};
  f.begin();
  f.chip.words[0] = 0x1850;
  Sample cached{};
  CHECK(f.device.readLatest(cached).ok());
  f.bus.trace.clear();
  OperationToken token{};
  if (kind == OperationKind::INITIALIZE) CHECK(f.device.startInitialize(0, 100, token).inProgress());
  if (kind == OperationKind::CONFIGURE) CHECK(f.device.startConfigure(f.config, 0, 100, token).inProgress());
  if (kind == OperationKind::RECOVER) CHECK(f.device.startRecover(0, 100, token).inProgress());
  if (kind == OperationKind::READ) CHECK(f.device.startRead(ReadKind::CONTINUOUS_FRESH, 0, 100, token).inProgress());
  if (kind == OperationKind::ADOPT) {
    CHECK(f.device.invalidateDeviceState().ok());
    CHECK(f.device.startAdopt(f.config.settings, 0, 100, token).inProgress());
  }
  const auto health = f.device.healthSnapshot();
  const auto settings = f.device.getSettingsSnapshot();
  auto rejected = token;
  const Config invalid{};
  for (auto state : {OperationState::ACTIVE, OperationState::RESULT_PENDING}) {
    const auto calls = f.clockCalls;
    auto& d = f.device;
    CHECK(d.bind(invalid).is(Err::BUSY) && d.begin(invalid).is(Err::BUSY));
    CHECK(d.begin().is(Err::BUSY) && d.recover().is(Err::BUSY) && d.reset().is(Err::BUSY));
    CHECK(d.end().is(Err::BUSY) && d.unbind().is(Err::BUSY) && d.invalidateDeviceState().is(Err::BUSY));
    CHECK(d.configure(invalid).is(Err::BUSY));
    CHECK(d.setMode(Mode::SHUTDOWN).is(Err::BUSY) && d.setCycle(Cycle::CODE_1).is(Err::BUSY));
    CHECK(d.setAveraging(Averaging::SAMPLES_1).is(Err::BUSY) && d.setLimits({0, 1}).is(Err::BUSY));
    CHECK(d.setTemperatureOffset(0.0).is(Err::BUSY));
    CHECK(d.setAlert(AlertMode::THERM, Polarity::ACTIVE_HIGH, PinFunction::THRESHOLD).is(Err::BUSY));
    CHECK(d.startInitialize(0, 0, rejected).is(Err::BUSY) && d.startRecover(0, 0, rejected).is(Err::BUSY));
    CHECK(d.startConfigure(invalid, 0, 0, rejected).is(Err::BUSY));
    CHECK(d.adopt(invalid.settings).is(Err::BUSY));
    CHECK(d.startAdopt(invalid.settings, 0, 0, rejected).is(Err::BUSY));
    CHECK(d.startRead(static_cast<ReadKind>(99), 0, 0, rejected).is(Err::BUSY) && rejected == token);
    ConfigurationObservation config{};
    config.raw = 123;
    Limits limits{77, 99};
    std::int16_t offset = 88;
    CHECK(d.readConfiguration(config).is(Err::BUSY) && config.raw == 123);
    CHECK(d.readLimits(limits).is(Err::BUSY) && limits.lowCounts == 77 && limits.highCounts == 99);
    CHECK(d.readTemperatureOffset(offset).is(Err::BUSY) && offset == 88);
    CHECK(d.verifyConfiguration().is(Err::BUSY));
    Sample sample{};
    sample.raw = 444;
    double temperature = -99;
    CHECK(d.readLatest(sample).is(Err::BUSY) && d.tryReadFresh(sample).is(Err::BUSY));
    CHECK(d.readFreshBlocking(sample, 0).is(Err::BUSY) && d.readOneShotBlocking(sample, 0).is(Err::BUSY));
    CHECK(sample.raw == 444 && d.readTemperature(temperature).is(Err::BUSY) && temperature == -99);
    IdentityInfo id{};
    id.raw = 222;
    RegisterObservation word{};
    word.raw = 333;
    RegisterSnapshot dump{};
    dump.wordCount = 9;
    EepromSnapshot eeprom{};
    eeprom.wordCount = 3;
    std::uint16_t shadow = 77;
    CHECK(d.probe().is(Err::BUSY) && d.readIdentity(id).is(Err::BUSY) && id.raw == 222);
    for (auto pointer : {0, 1, 4, 7, 15, 255}) {
      CHECK(d.readRegister(static_cast<std::uint8_t>(pointer), word).is(Err::BUSY) && word.raw == 333);
    }
    CHECK(d.readRegisterSnapshot(dump).is(Err::BUSY) && dump.wordCount == 9);
    CHECK(d.readEepromWord(0, shadow).is(Err::BUSY) && shadow == 77);
    CHECK(d.readEepromSnapshot(eeprom).is(Err::BUSY) && eeprom.wordCount == 3);
    const auto snap = d.getOperationSnapshot();
    CHECK(snap.state == state && snap.token == token && snap.kind == kind);
    if (kind == OperationKind::READ) CHECK(snap.readKind == ReadKind::CONTINUOUS_FRESH);
    else CHECK(!snap.readKind);
    CHECK(d.isBound() && d.identityInfo().raw == 0x1116);
    CHECK(d.isInitialized() == (kind != OperationKind::ADOPT) && d.isOnline() == d.isInitialized());
    CHECK(d.healthSnapshot().totalSuccess == health.totalSuccess && d.healthSnapshot().totalFailures == health.totalFailures);
    CHECK(d.getSettingsSnapshot().verifiedGeneration == settings.verifiedGeneration && d.configTrust() == settings.trust);
    CHECK(d.getLastSample(sample).ok() && sample.raw == cached.raw);
    AlertStatus events;
    CHECK(d.takeAlertEvents(events).ok() && !d.getAlertStatus().pendingHigh);
    CHECK(f.clockCalls == calls && f.bus.trace.empty());
    std::uint32_t age = UINT32_MAX;
    CHECK(d.getLastSampleAgeMs(age).ok() && age == f.tick - cached.observedAtMs && f.clockCalls == calls + 1);
    unsigned pinReads = f.pinReads;
    bool high = false;
    CHECK(d.readAlertPinLevel(high).ok() && high && f.pinReads == pinReads + 1);
    CHECK(f.bus.trace.empty());
    if (state == OperationState::ACTIVE) CHECK(d.cancel().is(Err::CANCELLED));
  }
  CHECK(f.take(token).status.is(Err::CANCELLED));
  CHECK(f.device.invalidateDeviceState().ok() && !f.device.isInitialized());
}

void passiveSnapshotAtExpiry(Model model) {
  Fixture f{model};
  const auto free = f.device.getOperationSnapshot();
  CHECK(free.state == OperationState::FREE && !free.kind && !free.readKind && !free.terminalStatus);
  CHECK(!free.nextPollAtMs && !f.device.operationActive() && !f.device.resultPending());
  CHECK(free.token == OperationToken{} && f.clockCalls == 0);
  f.begin();
  for (bool cancel : {true, false}) {
    OperationToken token{};
    CHECK(f.device.startRead(ReadKind::LATEST, UINT32_MAX, 10, token).inProgress());
    f.tick += 10;
    auto calls = f.clockCalls;
    for (unsigned i = 0; i < 2; ++i) {
      const auto active = f.device.getOperationSnapshot();
      CHECK(!active.nextPollAtMs && f.device.operationActive() && !f.device.resultPending());
      CHECK(active.state == OperationState::ACTIVE && active.kind == OperationKind::READ &&
            active.readKind == ReadKind::LATEST && active.token == token && !active.terminalStatus);
    }
    CHECK(f.clockCalls == calls);
    const auto expected = cancel ? Err::CANCELLED : Err::OPERATION_TIMEOUT;
    if (cancel) {
      CHECK(f.device.cancel().is(expected) && f.clockCalls == calls);
    } else {
      CHECK(f.device.poll(0, 0).is(expected) && f.clockCalls > calls);
    }
    calls = f.clockCalls;
    for (unsigned i = 0; i < 2; ++i) {
      const auto terminal = f.device.getOperationSnapshot();
      CHECK(!terminal.nextPollAtMs && !f.device.operationActive() && f.device.resultPending());
      CHECK(terminal.state == OperationState::RESULT_PENDING && terminal.kind == OperationKind::READ);
      CHECK(terminal.readKind == ReadKind::LATEST && terminal.token == token && terminal.terminalStatus &&
            terminal.terminalStatus->is(expected));
      CHECK(f.device.poll(UINT32_MAX, 255).is(expected));
    }
    const auto result = f.take(token);
    CHECK(result.status.is(expected) && result.callbackCount == 0 && !result.lastPhysicalStatus && !result.lastRead);
    const auto empty = f.device.getOperationSnapshot();
    CHECK(!empty.nextPollAtMs && !f.device.operationActive() && !f.device.resultPending());
    CHECK(empty.state == OperationState::FREE && empty.token == OperationToken{} && !empty.kind && !empty.readKind);
    CHECK(!empty.terminalStatus && f.bus.trace.empty() && f.clockCalls == calls);
  }
}

void parkedSnapshot(Model model) {
  Fixture f{model};
  CHECK(f.device.bind(f.config).ok());
  OperationToken token{};
  f.tick = 0xFFFFFFFBu;
  f.callbackMs = 1;
  CHECK(f.device.startInitialize(99, 10, token).inProgress());
  CHECK(f.device.poll(99, 1).inProgress());  // FIRST_ACK at 0xFFFFFFFC.
  CHECK(f.device.operationActive() && !f.device.resultPending());
  for (auto tick : {UINT32_MAX, 0u}) {
    f.tick = tick;
    const auto calls = f.clockCalls;
    const auto waiting = f.device.getOperationSnapshot();
    CHECK(waiting.state == OperationState::ACTIVE && waiting.nextPollAtMs == 0u);
    CHECK(!f.device.getSettingsSnapshot().startupReady && f.clockCalls == calls);
    CHECK(f.device.poll(99, 0).inProgress());
    CHECK(f.device.getOperationSnapshot().nextPollAtMs.has_value() == (tick != 0));
  }
  CHECK(f.bus.trace.size() == 1 && f.device.poll(99, 1).inProgress());
  CHECK(f.bus.trace.size() == 2 && f.device.getSettingsSnapshot().startupReady);
  CHECK(f.device.cancel().is(Err::CANCELLED));
  CHECK(f.take(token).callbackCount == 2);

  CHECK(f.device.invalidateDeviceState().ok());
  CHECK(f.device.startInitialize(0, 4, token).inProgress());
  CHECK(f.device.poll(0, 1).is(Err::OPERATION_TIMEOUT));  // Only 3 ms remain of the required 4.
  CHECK(f.device.resultPending() && !f.device.getOperationSnapshot().nextPollAtMs);
  CHECK(f.take(token).callbackCount == 1);
}

void passiveSettings(Model model) {
  Fixture f{model};
  f.begin();
  f.chip.words[1] |= 0x2000;
  ConfigurationObservation observation;
  CHECK(f.device.readConfiguration(observation).ok());
  const auto calls = f.clockCalls;
  const auto s = f.device.getSettingsSnapshot();
  CHECK(s.startupReady && s.readyPending && !s.eepromUnsafe);
  CHECK(f.device.getSettingsSnapshot().readyPending && f.clockCalls == calls && f.bus.trace.size() == 1);
  Sample sample;
  CHECK(f.device.readLatest(sample).ok() && !f.device.getSettingsSnapshot().readyPending);

  RegisterObservation word;
  f.chip.words[4] = 0x8000;
  CHECK(f.device.readRegister(4, word).ok() && f.device.getSettingsSnapshot().eepromUnsafe);
  f.chip.words[4] = 0;
  CHECK(f.device.bind(f.config).ok());
  CHECK(f.device.readRegister(4, word).ok());
  const auto rebound = f.device.getSettingsSnapshot();
  CHECK(!rebound.startupReady && !rebound.readyPending && rebound.eepromUnsafe);
  CHECK(f.device.invalidateDeviceState().ok() && !f.device.getSettingsSnapshot().eepromUnsafe);
}

void resultTakenExactlyOnce() {
  Fixture a, b;
  CHECK(a.device.bind(a.config).ok() && b.device.bind(b.config).ok());
  OperationResult out;
  out.callbackCount = 177;
  CHECK(a.device.poll(0, 1).is(Err::RESULT_NOT_AVAILABLE) && a.device.cancel().is(Err::RESULT_NOT_AVAILABLE));
  CHECK(a.device.takeResult({}, out).is(Err::RESULT_NOT_AVAILABLE) && out.callbackCount == 177);
  OperationToken token{}, foreign{};
  CHECK(a.device.startInitialize(0, 100, token).inProgress());
  CHECK(b.device.startRecover(0, 100, foreign).inProgress());
  CHECK(token.serial == 1 && foreign.serial == 1 && foreign != token);
  CHECK(a.device.takeResult(token, out).is(Err::RESULT_NOT_AVAILABLE) && out.callbackCount == 177);
  CHECK(a.device.cancel().is(Err::CANCELLED) && a.device.cancel().is(Err::BUSY));
  CHECK(a.device.takeResult(foreign, out).is(Err::TOKEN_MISMATCH) && out.callbackCount == 177);
  CHECK(a.device.poll(0, 0).is(Err::CANCELLED) && a.take(token).status.is(Err::CANCELLED));
  CHECK(a.device.takeResult(token, out).is(Err::RESULT_NOT_AVAILABLE) && out.callbackCount == 177);
  CHECK(a.device.end().ok() && a.device.unbind().ok() && a.device.bind(a.config).ok());
  OperationToken next{};
  CHECK(a.device.startRecover(0, 1000, next).inProgress());
  CHECK(next.issuer == token.issuer && next.serial == 2);
  a.advanceClock = true;
  auto status = a.device.poll(0, 255);
  for (unsigned turn = 0; turn < 32 && status.inProgress(); ++turn) status = a.device.poll(0, 255);
  CHECK(status.ok() && a.device.isInitialized() && !a.bus.trace.empty());
  a.bus.trace.clear();
  CHECK(a.device.takeResult(token, out).is(Err::TOKEN_MISMATCH) && out.callbackCount == 177);
  CHECK(a.take(next).status.ok());
  detail::OperationTestAccess::leaveOneSerial(a.device);
  OperationToken last{};
  CHECK(a.device.startConfigure(a.config, 0, 100, last).inProgress());
  CHECK(last.serial == UINT32_MAX && a.device.cancel().is(Err::CANCELLED));
  CHECK(a.take(last).status.is(Err::CANCELLED));
  CHECK(a.device.end().ok() && a.device.bind(a.config).ok());
  auto unchanged = foreign;
  CHECK(a.device.startInitialize(0, 100, unchanged).is(Err::WORK_LIMIT));
  CHECK(unchanged == foreign && a.device.getOperationSnapshot().state == OperationState::FREE);
  CHECK(b.device.cancel().is(Err::CANCELLED) && b.take(foreign).status.is(Err::CANCELLED));
  CHECK(a.bus.trace.empty() && b.bus.trace.empty());
}

void abandonedReadiness() {
  for (const bool cancel : {true, false}) {
    Fixture f;
    f.begin();
    f.tick += 20000;  // The first continuous CONFIG poll is due.
    f.chip.words[1] |= 0xA000;
    OperationToken token{};
    CHECK(f.device.startRead(ReadKind::CONTINUOUS_FRESH, 0, 100, token).inProgress());
    CHECK(f.device.poll(0, 2).inProgress());
    CHECK(f.bus.trace.size() == 2 && f.bus.trace[1].tx[0] == 1);
    if (cancel) CHECK(f.device.cancel().is(Err::CANCELLED));
    else {
      f.tick += 100;
      CHECK(f.device.poll(0, 0).is(Err::OPERATION_TIMEOUT));
    }
    const auto abandoned = f.take(token);
    CHECK(!abandoned.sample && (abandoned.observedFlags & 0xA000) == 0xA000);
    f.tick += 20000;
    f.bus.trace.clear();
    CHECK(f.device.startRead(ReadKind::CONTINUOUS_FRESH, 0, 100, token).inProgress());
    CHECK(f.device.poll(0, 255).is(Err::OPERATION_TIMEOUT));
    const auto missed = f.take(token);
    CHECK(!missed.sample && missed.callbackCount == 2 && missed.lastRead && missed.lastRead->pointer == 1);
    AlertStatus alerts{};
    CHECK(f.device.takeAlertEvents(alerts).ok() && alerts.pendingHigh);
  }
}

Status readTemp(Device& d, std::uint32_t remaining) {
  std::uint16_t raw = 0;
  const auto transfer = detail::readWord(detail::RegisterTransport::tracked(d), 0, raw, remaining);
  detail::DeviceEvidence{d}.observeTemperature(transfer);
  if (transfer.status.ok()) {
    Sample sample;
    sample.raw = raw;
    sample.observedAtMs = *transfer.completedMs;
    sample.timestampValid = true;
    detail::Operations{d}.stageSample(sample);
  }
  return transfer.status;
}

Status readGuard(Device& d, std::uint32_t remaining) {
  std::uint16_t guard = 0;
  return detail::readWord(detail::RegisterTransport::tracked(d), 4, guard, remaining).status;
}

Status observeConfig(Device& d, std::uint32_t remaining) {
  std::uint16_t raw{};
  const auto transfer = detail::readWord(detail::RegisterTransport::tracked(d), 1, raw, remaining);
  return detail::DeviceEvidence{d}.observeRegister(1, raw, transfer, nullptr, ConfigReadSource::ACQUISITION);
}

void pollBudgetAndDeadline() {
  Fixture f;
  CHECK(f.device.bind(f.config).ok());
  auto successiveReads = [](Device& d, std::uint32_t remaining) {
    auto& f = Fixture::owner(d);
    const auto status = readGuard(d, remaining);
    return !status.ok() || ++f.dispatches == 4 ? status : pending;
  };
  auto token = f.admit(successiveReads);
  CHECK(f.device.poll(UINT32_MAX, 0).inProgress() && f.dispatches == 0 && f.bus.trace.empty());
  CHECK(f.device.poll(UINT32_MAX, 1).inProgress() && f.dispatches == 1 && f.bus.trace.size() == 1);
  CHECK(f.device.poll(0, 2).inProgress() && f.dispatches == 3 && f.bus.trace.size() == 3);
  CHECK(f.device.poll(UINT32_MAX, 255).ok() && f.take(token).callbackCount == 4);
  CHECK(f.bus.trace.size() == 4);
  for (const auto& frame : f.bus.trace) CHECK(frame.combinedRead && frame.tx[0] == 4 && frame.rxLen == 2);
  f.bus.trace.clear();

  for (bool finishAtLimit : {true, false}) {
    f.dispatches = 0;
    Step step = [](Device& d, std::uint32_t) { ++Fixture::owner(d).dispatches; return pending; };
    if (finishAtLimit) step = [](Device& d, std::uint32_t) {
      return ++Fixture::owner(d).dispatches == 256 ? Status::Ok() : pending;
    };
    token = f.admit(step);
    for (unsigned turn = 1; turn <= 7; ++turn) {
      CHECK(f.device.poll(0, 255).inProgress() && f.dispatches == turn * 32);
    }
    const auto expected = finishAtLimit ? Err::OK : Err::WORK_LIMIT;
    CHECK(f.device.poll(0, 255).is(expected) && f.dispatches == 256);
    CHECK(f.take(token).status.is(expected) && f.bus.trace.empty());
  }

  f.config.clockResolutionMs = 10;
  CHECK(f.device.bind(f.config).ok());
  for (auto timeout : {10u, 0x7FFFFFFFu}) {
    f.tick = 40;
    token = f.admit(finishLocally, timeout);
    const auto wholeTicksMs = timeout == 10 ? 10u : 2147483640u;
    f.tick += wholeTicksMs - 10;
    CHECK(f.device.poll(0, 0).inProgress());
    f.tick += 10;
    CHECK(f.device.poll(0, 0).is(Err::OPERATION_TIMEOUT) && f.take(token).callbackCount == 0);
  }
  auto readAndWait = [](Device& d, std::uint32_t remaining) {
    const auto status = readGuard(d, remaining);
    if (!status.ok() || ++Fixture::owner(d).dispatches == 2) return status;
    return detail::Operations{d}.waitForUs(3000);
  };
  f.tick = 50;
  f.dispatches = 0;
  token = f.admit(readAndWait, 49);  // Four whole ticks.
  CHECK(f.device.poll(0, 1).inProgress() && f.bus.trace.back().timeoutMs == 40);
  f.tick = 60;
  CHECK(f.device.poll(UINT32_MAX, 255).inProgress() && f.bus.trace.size() == 1);
  f.tick = 70;
  CHECK(f.device.poll(0, 1).ok() && f.dispatches == 2 && f.bus.trace.back().timeoutMs == 20);
  CHECK(f.take(token).callbackCount == 2);

  f.dispatches = 0;
  token = f.admit(readAndWait);
  CHECK(f.device.poll(0, 1).inProgress() && f.dispatches == 1);
  for (unsigned i = 0; i < 1000000; ++i) CHECK(f.device.poll(0, 255).inProgress());
  CHECK(f.device.poll(UINT32_MAX, 0).inProgress());
  CHECK(f.device.poll(0, 1).is(Err::WORK_LIMIT));
  CHECK(f.take(token).callbackCount == 1 && f.dispatches == 1);

  // Elapsed time during a local terminal dispatch still precedes publication.
  token = f.admit([](Device& d, std::uint32_t) {
    Fixture::owner(d).tick += 10;
    return Status::Ok();
  }, 19);
  CHECK(f.device.poll(0, 1).is(Err::OPERATION_TIMEOUT));
  CHECK(f.take(token).callbackCount == 0);

  // Time spent on the last CPU-only dispatch takes precedence over work exhaustion.
  f.dispatches = 0;
  token = f.admit([](Device& d, std::uint32_t) {
    auto& fixture = Fixture::owner(d);
    if (++fixture.dispatches == 256) fixture.tick += 10;
    return pending;
  }, 10);
  for (unsigned i = 0; i < 7; ++i) CHECK(f.device.poll(0, 255).inProgress());
  CHECK(f.device.poll(0, 255).is(Err::OPERATION_TIMEOUT));
  CHECK(f.take(token).callbackCount == 0 && f.dispatches == 256);

  // Dispatch 256 can also reach expiry after its physical read completes.
  f.dispatches = 0;
  f.bus.trace.clear();
  const auto readTick = f.tick;
  token = f.admit([](Device& d, std::uint32_t remaining) {
    auto& fixture = Fixture::owner(d);
    if (++fixture.dispatches != 256) return pending;
    const auto status = readGuard(d, remaining);
    if (!status.ok()) return status;
    fixture.tick += 10;
    return pending;
  }, 10);
  for (unsigned i = 0; i < 7; ++i) CHECK(f.device.poll(0, 255).inProgress());
  CHECK(f.device.poll(0, 255).is(Err::OPERATION_TIMEOUT));
  const auto expired = f.take(token);
  CHECK(expired.status.is(Err::OPERATION_TIMEOUT) && f.dispatches == 256);
  CHECK(f.bus.trace.size() == 1 && expired.callbackCount == 1);
  CHECK(expired.lastPhysicalStatus && expired.lastPhysicalStatus->ok());
  CHECK(expired.lastRead && expired.lastRead->pointer == 4 && expired.lastRead->raw == f.chip.words[4]);
  CHECK(expired.lastRead->observedAtMs == readTick);

  // The clock can advance between phase dispatch and the actual transfer.
  f.bus.trace.clear();
  token = f.admit([](Device& d, std::uint32_t remaining) {
    Fixture::owner(d).tick += 10;
    return readGuard(d, remaining);
  }, 10);
  CHECK(f.device.poll(0, 1).is(Err::OPERATION_TIMEOUT) && f.bus.trace.empty());
  CHECK(f.take(token).callbackCount == 0);

  // The physical boundary also enforces one callback per phase dispatch.
  token = f.admit([](Device& d, std::uint32_t remaining) {
    const auto first = readGuard(d, remaining);
    return first.ok() ? readGuard(d, remaining) : first;
  });
  CHECK(f.device.poll(0, 1).is(Err::WORK_LIMIT));
  const auto limited = f.take(token);
  CHECK(f.bus.trace.size() == 1 && limited.callbackCount == 1 && limited.lastPhysicalStatus);
  CHECK(limited.lastPhysicalStatus->ok());
  CHECK(limited.lastRead && limited.lastRead->pointer == 4);
}

void publicLatestAtExpiry() {
  // An empty outcome expires before dispatch. The other cases return at equality.
  const std::optional<Err> outcomes[] = {std::nullopt, Err::OK, Err::I2C_SHORT_TRANSFER, Err::I2C_NACK_DATA};
  for (const auto physical : outcomes) {
    Fixture f;
    f.begin();
    f.chip.words[0] = 0x0D00;
    Sample prior;
    CHECK(f.device.readLatest(prior).ok());
    f.bus.trace.clear();
    const auto health = f.device.healthSnapshot();
    f.tick = 0xFFFFFFF8u;
    OperationToken token{};
    CHECK(f.device.startRead(ReadKind::LATEST, 100000, 12, token).inProgress());
    f.chip.words[0] = 0x0C80;
    if (physical == Err::I2C_SHORT_TRANSFER) {
      // The mock adapter receives one byte and derives its terminal error from the count.
      TransferOutcome fault;
      fault.receivedBytes = 1;
      fault.consumeOnFailure = true;
      f.bus.script.push_back(fault);
    } else if (physical == Err::I2C_NACK_DATA) {
      f.bus.script.push_back({Status::Error(*physical, "Fixture NACK", 17)});
    }
    f.tick = physical ? 1 : 4;
    f.callbackMs = 3;
    CHECK(f.device.poll(0, physical ? 255 : 0).is(Err::OPERATION_TIMEOUT));
    const auto calls = f.clockCalls;
    CHECK(f.device.poll(UINT32_MAX, 255).is(Err::OPERATION_TIMEOUT));
    Sample value;
    CHECK(f.device.readLatest(value).is(Err::BUSY));
    const auto result = f.take(token);
    CHECK(f.clockCalls == calls && f.bus.trace.size() == result.callbackCount);
    CHECK(result.kind == OperationKind::READ && result.readKind == ReadKind::LATEST);
    CHECK(result.status.is(Err::OPERATION_TIMEOUT) && !result.sample && !result.writePossible);
    if (physical) {
      CHECK(result.callbackCount == 1 && f.bus.trace[0].timeoutMs == 3 && f.bus.trace[0].tx[0] == 0);
      CHECK(result.lastPhysicalStatus && result.lastPhysicalStatus->is(*physical));
    }
    const auto after = f.device.healthSnapshot();
    if (physical == Err::OK) {
      CHECK(after.totalSuccess == health.totalSuccess + 1 && after.totalFailures == health.totalFailures);
      CHECK(result.lastRead && result.lastRead->pointer == 0 && result.lastRead->raw == 0x0C80);
      CHECK(result.lastRead->observedAtMs == 4 && result.lastRead->readClearMask == 0x2000);
      CHECK(result.lastRead->identity.model == f.config.model && result.readClearMask == 0x2000);
    } else if (physical) {
      CHECK(after.totalFailures == health.totalFailures + 1 && after.totalSuccess == health.totalSuccess);
      CHECK(!result.lastRead && result.possibleReadClearMask == 0x2000 && after.lastErrorMs == 4);
      if (physical == Err::I2C_SHORT_TRANSFER) {
        CHECK(f.bus.trace[0].rx == std::vector<std::uint8_t>{0x0C} && result.lastPhysicalStatus->detail == 1);
      } else {
        CHECK(result.lastPhysicalStatus->detail == 17);
      }
    } else {
      CHECK(result.callbackCount == 0 && !result.lastRead && !result.lastPhysicalStatus);
      CHECK(result.readClearMask == 0 && result.possibleReadClearMask == 0);
      CHECK(after.totalFailures == health.totalFailures && after.totalSuccess == health.totalSuccess);
    }
    CHECK(f.device.getLastSample(value).ok() && value.raw == 0x0D00 && value.observedAtMs == prior.observedAtMs);
    CHECK(f.device.configTrust() == ConfigTrust::VERIFIED);
  }
  Fixture f;
  f.begin();
  f.tick = 100;
  OperationToken token{};
  CHECK(f.device.startRead(ReadKind::LATEST, 0, 12, token).inProgress());
  --f.tick;  // Unsigned elapsed time exceeds the entire remaining budget.
  CHECK(f.device.poll(101, 1).is(Err::OPERATION_TIMEOUT));
  const auto expired = f.take(token);
  CHECK(expired.status.is(Err::OPERATION_TIMEOUT) && !expired.lastPhysicalStatus && f.bus.trace.empty());
}

OperationToken triggerOneShot(Fixture& f) {
  const auto count = f.bus.trace.size();
  OperationToken token{};
  CHECK(f.device.startRead(ReadKind::ONE_SHOT, 0, 500, token).inProgress());
  CHECK(f.device.poll(0, 5).inProgress() && f.bus.trace.size() == count + 5);
  CHECK((f.bus.trace.back().tx == std::vector<std::uint8_t>{1, 0x0E, 0x20}));
  CHECK(detail::OperationTestAccess::ownsTrigger(f.device));
  return token;
}

void endDiscardsTrigger() {
  Fixture f;
  f.config.settings.mode = Mode::SHUTDOWN;
  f.begin();
  const auto token = triggerOneShot(f);
  CHECK(f.device.cancel().is(Err::CANCELLED) && f.take(token).writePossible);
  CHECK(detail::OperationTestAccess::ownsTrigger(f.device));
  CHECK(f.device.end().ok() && !detail::OperationTestAccess::ownsTrigger(f.device));
  CHECK(f.bus.trace.size() == 5 && !f.device.isInitialized());
  f.advanceClock = true;
  CHECK(f.device.begin().ok() && f.device.isInitialized());
}

void powerLossDuringOneShot(bool cooperative) {
  Fixture f;
  f.config.settings.mode = Mode::SHUTDOWN;
  f.config.settings.limits = {-256, 1500};
  f.config.settings.managedOffsetCounts = -32;
  f.begin();
  const Config saved = f.config;
  const auto verified = f.device.getSettingsSnapshot();
  f.chip.words[0] = 0x0D00;
  Sample prior;
  CHECK(f.device.readLatest(prior).ok());
  f.bus.script.push_back({Status::Error(Err::I2C_BUS, "previous bus fault", 73)});
  Sample sample;
  CHECK(f.device.readLatest(sample).is(Err::I2C_BUS));
  f.chip.words[1] |= 0xA000;
  f.bus.trace.clear();
  auto token = triggerOneShot(f);
  const auto event = f.device.getAlertStatus().firstEvent;
  CHECK(event && event->profileGeneration == prior.profileGeneration);
  const auto health = f.device.healthSnapshot();
  const auto clocks = f.clockCalls;

  // Power is lost during the conversion wait. Stop servicing the job immediately.
  CHECK(f.device.invalidateDeviceState().is(Err::BUSY));
  CHECK(f.device.cancel().is(Err::CANCELLED));
  CHECK(f.device.invalidateDeviceState().is(Err::BUSY) && f.device.recover().is(Err::BUSY));
  const auto stopped = f.take(token);
  CHECK(stopped.status.is(Err::CANCELLED) && stopped.writePossible && !stopped.sample);
  CHECK(stopped.observedFlags == 0xA000 && stopped.callbackCount == 5);
  CHECK(detail::OperationTestAccess::ownsTrigger(f.device));
  CHECK(f.device.invalidateDeviceState().ok() && !detail::OperationTestAccess::ownsTrigger(f.device));
  CHECK(f.device.isBound() && !f.device.isInitialized());
  CHECK(f.device.startRead(ReadKind::ONE_SHOT, 0, 500, token).is(Err::NOT_INITIALIZED));
  const auto invalid = f.device.getSettingsSnapshot();
  CHECK(invalid.trust == ConfigTrust::UNKNOWN && !invalid.config && !invalid.low && !invalid.high && !invalid.offset);
  CHECK(invalid.verifiedGeneration == verified.verifiedGeneration && invalid.verifiedAtMs == verified.verifiedAtMs);
  CHECK(invalid.desired.mode == Mode::SHUTDOWN && invalid.desired.managedOffsetCounts == -32);
  CHECK(invalid.desired.limits.lowCounts == -256 && invalid.desired.limits.highCounts == 1500);
  const auto retained = f.device.healthSnapshot();
  CHECK(retained.totalFailures == health.totalFailures && retained.totalSuccess == health.totalSuccess);
  CHECK(retained.lastError.is(Err::I2C_BUS) && retained.lastError.detail == 73);
  CHECK(retained.lastErrorMs == health.lastErrorMs && retained.lastSuccessMs == health.lastSuccessMs);
  const auto alerts = f.device.getAlertStatus();
  CHECK(alerts.pendingHigh && alerts.possibleLoss && alerts.firstEvent && alerts.firstEvent->observedAtMs == event->observedAtMs);
  CHECK(f.device.getLastSample(sample).ok() && sample.raw == prior.raw && sample.observedAtMs == prior.observedAtMs);
  CHECK(f.bus.trace.size() == 5 && f.clockCalls == clocks);

  auto replay = [&] {
    if (!cooperative) return f.device.recover();
    CHECK(f.device.startRecover(UINT32_MAX, 500, token).inProgress());
    Status status;
    for (unsigned i = 0; i < 50; ++i) {
      status = f.device.poll(0, 1);
      if (!status.inProgress()) break;
    }
    CHECK(!status.inProgress() && f.take(token).status.is(status.code));
    return status;
  };
  f.advanceClock = true;
  f.bus.trace.clear();
  f.bus.script.push_back({Status::Error(Err::I2C_NACK_ADDR, "unpowered")});
  CHECK(replay().is(Err::I2C_NACK_ADDR) && f.bus.trace.size() == 1 && f.bus.trace[0].tx[0] == 15);
  auto image = f.chip.words;
  image[1] = 0x0020;
  image[2] = 0;
  image[3] = 0;
  image[7] = 0x0100;
  f.chip.loadProgrammedStartup(image);
  f.tick += 1000;
  f.chip.words[15] = 0x1116;
  CHECK(replay().is(Err::IDENTITY_MISMATCH) && f.bus.trace.size() == 2 && f.bus.trace[1].tx[0] == 15);
  f.chip.words[15] = 0x0117;
  f.chip.words[4] = 0xC000;
  CHECK(replay().is(Err::EEPROM_UNSAFE) && f.bus.trace.size() == 4);
  CHECK(f.bus.trace[2].tx[0] == 15 && f.bus.trace[3].tx[0] == 4);
  for (const auto& frame : f.bus.trace) CHECK(frame.combinedRead);
  f.chip.words[4] = 0;  // Owner corrected EUN and maintains stable power through replay.
  CHECK(f.device.invalidateDeviceState().ok());
  f.bus.trace.clear();
  if (cooperative) {
    f.advanceClock = false;
    CHECK(f.device.startRecover(12345, 500, token).inProgress());
    f.callbackMs = 7;
    CHECK(f.device.poll(0, 1).inProgress() && f.bus.trace.size() == 1 && f.bus.trace[0].tx[0] == 15);
    f.callbackMs = 0;
    f.chip.words[4] = 0x4000;
    f.tick += 3;
    CHECK(f.device.poll(UINT32_MAX, 1).inProgress() && f.bus.trace.size() == 1);
    ++f.tick;
    CHECK(f.device.poll(0, 1).inProgress() && f.bus.trace.size() == 2 && f.bus.trace.back().tx[0] == 4);
    f.chip.words[4] = 0;
    ++f.tick;
    CHECK(f.device.poll(100000, 1).inProgress() && f.bus.trace.size() == 2);
    ++f.tick;
    CHECK(f.device.poll(0, 1).inProgress() && f.bus.trace.size() == 3 && f.bus.trace.back().tx[0] == 4);
    CHECK(f.device.poll(0, 255).ok() && f.take(token).status.ok());
  } else {
    CHECK(replay().ok());
    CHECK(f.bus.trace.size() >= 2 && f.bus.trace[0].tx[0] == 15 && f.bus.trace[1].tx[0] == 4);
  }
  std::vector<std::vector<std::uint8_t>> writes;
  for (const auto& frame : f.bus.trace) {
    CHECK(frame.address == saved.i2cAddress);
    if (!frame.combinedRead) writes.push_back(frame.tx);
  }
  const std::vector<std::vector<std::uint8_t>> expected{
      {1, 0x06, 0x20}, {3, 0xFF, 0x00}, {2, 0x05, 0xDC}, {7, 0xFF, 0xE0}, {1, 0x06, 0x20}};
  CHECK(writes == expected && f.device.isInitialized() && f.device.configTrust() == ConfigTrust::VERIFIED);
  CHECK(f.device.getSettingsSnapshot().verifiedGeneration == verified.verifiedGeneration + 1);
  CHECK(f.device.getLastSample(sample).ok() && sample.profileGeneration == prior.profileGeneration);
  f.advanceClock = true;
  CHECK(f.device.configure(saved).ok());
}

void lastCallbackEvidence() {
  // Copy an actual timely READ sample. A zero clock tick is valid.
  Fixture f;
  f.begin();
  f.tick = 0;
  f.chip.words[0] = 0x1234;
  auto token = f.admit(readTemp, 10, OperationKind::READ);
  CHECK(f.device.poll(90, 1).ok());
  auto result = f.take(token);
  CHECK(result.lastRead && result.lastRead->observedAtMs == 0);
  CHECK(result.sample && result.sample->raw == 0x1234 && result.sample->timestampValid);
  Sample copy;
  CHECK(f.device.getLastSample(copy).ok() && copy.raw == 0x1234 && copy.observedAtMs == 0);

  // A read staged for later publication still belongs to the active job.
  // Cancel and observed expiry each retain the callback and the old cache.
  f.chip.words[0] = 0x5678;
  for (bool cancel : {false, true}) {
    token = f.admit([](Device& d, std::uint32_t remaining) {
      const auto status = readTemp(d, remaining);
      return status.ok() ? pending : status;
    }, 10, OperationKind::READ);
    CHECK(f.device.poll(0, 1).inProgress());
    const auto capturedAt = f.tick;
    const auto callbacks = f.bus.trace.size();
    f.tick += 10;
    const auto expected = cancel ? Err::CANCELLED : Err::OPERATION_TIMEOUT;
    CHECK((cancel ? f.device.cancel() : f.device.poll(0, 0)).is(expected));
    result = f.take(token);
    CHECK(result.status.is(expected) && !result.sample && result.callbackCount == 1);
    CHECK(result.lastRead && result.lastRead->raw == 0x5678 && result.lastRead->observedAtMs == capturedAt);
    CHECK(result.lastRead->trust == ConfigTrust::VERIFIED && result.lastRead->identity.compatible);
    CHECK(f.bus.trace.size() == callbacks && f.device.getLastSample(copy).ok() && copy.raw == 0x1234);
  }

  // A subsequent write always replaces the last physical status and observation.
  auto readThenWrite = [](Device& d, std::uint32_t remaining) {
    if (++Fixture::owner(d).dispatches == 1) {
      const auto status = readGuard(d, remaining);
      return status.ok() ? pending : status;
    }
    const auto transfer = detail::writeWord(detail::RegisterTransport::tracked(d), 3, 0x1800,
        {detail::WritePurpose::LIMIT, true, true}, remaining);
    detail::DeviceEvidence{d}.observeWrite(3, 0x1800, transfer);
    return transfer.status;
  };
  for (auto physical : {Err::OK, Err::I2C_NACK_DATA}) {
    f.dispatches = 0;
    token = f.admit(readThenWrite);
    CHECK(f.device.poll(0, 1).inProgress());
    if (physical != Err::OK) {
      TransferOutcome fault;
      fault.status = Status::Error(physical, "Ambiguous write");
      fault.failedWriteWord = 0x1800;
      f.bus.script.push_back(fault);
    }
    CHECK(f.device.poll(0, 1).is(physical));
    result = f.take(token);
    CHECK(result.callbackCount == 2 && result.writePossible && !result.lastRead && !result.sample);
    CHECK(result.lastPhysicalStatus && result.lastPhysicalStatus->is(physical));
    if (physical != Err::OK) CHECK(f.device.configTrust() == ConfigTrust::DIRTY);
  }
  for (bool alertsFirst : {true, false}) {
    f.chip.words[1] = 0xA220;  // HIGH and READY, alert mode.
    token = f.admit(observeConfig);
    CHECK(f.device.poll(0, 1).ok());
    AlertStatus alerts;
    if (alertsFirst) CHECK(f.device.takeAlertEvents(alerts).ok() && alerts.pendingHigh);
    result = f.take(token);
    if (!alertsFirst) CHECK(f.device.takeAlertEvents(alerts).ok() && alerts.pendingHigh);
    CHECK(result.lastRead && result.lastRead->raw == 0xA220 && result.lastRead->pointer == 1);
    CHECK(result.readClearMask == 0xE000 && (result.observedFlags & 0xE000) == 0xA000);
    CHECK(!f.device.getAlertStatus().pendingHigh);
  }
  // Take HIGH while still ACTIVE. A subsequent short CONFIG may lose another
  // alert, but must retain the earlier acknowledged flags and discard lastRead.
  auto observeTwice = [](Device& d, std::uint32_t remaining) {
    const auto status = observeConfig(d, remaining);
    return status.ok() ? pending : status;
  };
  f.chip.words[1] = 0xA220;
  token = f.admit(observeTwice);
  CHECK(f.device.poll(0, 1).inProgress());
  AlertStatus events;
  CHECK(f.device.takeAlertEvents(events).ok() && events.pendingHigh);
  TransferOutcome shortConfig;
  shortConfig.receivedBytes = 1;
  shortConfig.consumeOnFailure = true;
  shortConfig.status = Status::Error(Err::I2C_SHORT_TRANSFER, "Incomplete CONFIG");
  f.bus.script.push_back(shortConfig);
  CHECK(f.device.poll(0, 1).is(Err::I2C_SHORT_TRANSFER));
  result = f.take(token);
  CHECK(result.callbackCount == 2 && !result.lastRead && !result.writePossible);
  CHECK(result.possibleReadClearMask == 0xE000 && result.readClearMask == 0xE000);
  CHECK((result.observedFlags & 0xE000) == 0xA000 && f.device.getAlertStatus().possibleLoss);
}

void allocationFreeLifecycle() {
  Fixture f;
  // The vector-backed fake retains entire frames. Isolate the core using a fixed two-byte callback.
  unsigned reads = 0;
  f.config.i2cUser = &reads;
  f.config.i2cWriteRead = [](std::uint8_t, const std::uint8_t*, std::size_t, std::uint8_t* rx,
                             std::size_t, std::uint32_t, void* user) {
    ++*static_cast<unsigned*>(user);
    rx[0] = rx[1] = 0;
    return Status::Ok();
  };
  CHECK(f.device.bind(f.config).ok());
  const auto before = allocations;
  auto token = f.admit(readGuard);
  CHECK(f.device.getOperationSnapshot().state == OperationState::ACTIVE);
  CHECK(f.device.poll(0, 0).inProgress() && f.device.poll(0, 1).ok());
  CHECK(f.take(token).callbackCount == 1 && reads == 1);
  token = f.admit(readGuard);
  CHECK(f.device.cancel().is(Err::CANCELLED));
  CHECK(f.device.getOperationSnapshot().state == OperationState::RESULT_PENDING);
  CHECK(f.take(token).callbackCount == 0 && reads == 1 && allocations == before);
  CHECK(f.device.startInitialize(0, 100, token).inProgress());
  CHECK(f.device.poll(0, 1).is(Err::IDENTITY_MISMATCH));
  CHECK(f.take(token).callbackCount == 1 && reads == 2 && allocations == before);
}

// Plain word storage keeps all allocation inside the measured driver calls
// visible. Only the synchronous profile and TEMP frames used below are legal.
struct CountedBus {
  FakeTmp11xDevice::RegisterWords words{};
  unsigned reads = 0;
  unsigned writes = 0;
  std::uint32_t clockCalls = 0;

  static Status read(std::uint8_t address, const std::uint8_t* tx, std::size_t txLen,
                     std::uint8_t* rx, std::size_t rxLen, std::uint32_t grant, void* user) {
    auto& bus = *static_cast<CountedBus*>(user);
    CHECK(address == 0x49 && tx && txLen == 1 && rx && rxLen == 2 && grant > 0 && grant <= 50);
    CHECK(tx[0] <= 0x04 || tx[0] == 0x07 || tx[0] == 0x0F);
    const auto word = bus.words[tx[0]];
    rx[0] = static_cast<std::uint8_t>(word >> 8);
    rx[1] = static_cast<std::uint8_t>(word);
    ++bus.reads;
    return Status::Ok();
  }

  static Status write(std::uint8_t address, const std::uint8_t* tx, std::size_t len,
                      std::uint32_t grant, void* user) {
    auto& bus = *static_cast<CountedBus*>(user);
    CHECK(address == 0x49 && tx && len == 3 && grant > 0 && grant <= 50);
    CHECK(tx[0] == 0x01 || tx[0] == 0x02 || tx[0] == 0x03);
    if (tx[0] == 0x01) CHECK((tx[2] & 0x03) == 0);  // No reset command.
    bus.words[tx[0]] = static_cast<std::uint16_t>((tx[1] << 8) | tx[2]);
    ++bus.writes;
    return Status::Ok();
  }
};

void allocationFreePublicOperations(Model model) {
  const bool hasOffset = model != Model::TMP116 && model != Model::TMP116N;
  CountedBus bus;
  bus.words[0x0F] = hasOffset ? 0x2117 : 0x1116;
  bus.words[0x07] = 0x3456;
  bus.words[0x00] = 0xFC80;
  Config config;
  config.model = model;
  config.i2cAddress = 0x49;
  config.i2cWriteRead = CountedBus::read;
  config.i2cWrite = CountedBus::write;
  config.i2cUser = config.timeUser = &bus;
  config.nowMs = [](void* user) { return ++static_cast<CountedBus*>(user)->clockCalls; };
  const auto before = allocations;
  Device device;
  CHECK(device.bind(config).ok() && bus.reads == 0 && bus.writes == 0 && bus.clockCalls == 0);
  const unsigned applyReads = hasOffset ? 11 : 10;  // Optional unmanaged OFFSET readback.
  auto checkApply = [&](auto operation, unsigned parkedClockReads) {
    const auto reads = bus.reads, writes = bus.writes;
    const auto start = bus.clockCalls;
    CHECK(operation().ok());
    CHECK(bus.reads - reads == applyReads && bus.writes - writes == 4);
    // Budget start, then dispatch/transfer completion/step completion per
    // frame. First initialization also parks twice at the 1 ms clock rate.
    CHECK(bus.clockCalls - start == 1 + 3 * (applyReads + 4) + parkedClockReads);
    CHECK(allocations == before);
  };
  checkApply([&] { return device.begin(); }, 2);
  config.settings.polarity = Polarity::ACTIVE_HIGH;
  config.settings.limits = {-256, 384};
  checkApply([&] { return device.configure(config); }, 0);
  bus.words[1] = bus.words[2] = bus.words[3] = 0;  // Outside drift before explicit replay.
  checkApply([&] { return device.recover(); }, 0);
  CHECK(bus.words[1] == 0x0228 && bus.words[2] == 0x0180 && bus.words[3] == 0xFF00);
  CHECK(bus.words[7] == 0x3456);
  const auto start = bus.clockCalls;
  Sample sample;
  CHECK(device.readLatest(sample).ok() && sample.raw == 0xFC80 && sample.celsius == -7.0);
  CHECK(sample.timestampValid && sample.observedAtMs == start + 1 && bus.clockCalls == start + 1);
  CHECK(device.end().ok() && allocations == before);
  CHECK(bus.reads == 3 * applyReads + 1 && bus.writes == 12 && bus.clockCalls == start + 1);
}

}  // namespace

int main() {
  admissionPreservesBinding();
  for (auto kind : {OperationKind::INITIALIZE, OperationKind::CONFIGURE, OperationKind::RECOVER,
                    OperationKind::READ, OperationKind::ADOPT}) {
    occupiedInstanceRejectsLiveCalls(kind);
  }
  for (auto model : {Model::TMP116, Model::TMP116N, Model::TMP117, Model::TMP117M, Model::TMP117N, Model::TMP119}) {
    passiveSnapshotAtExpiry(model);
    parkedSnapshot(model);
    passiveSettings(model);
    allocationFreePublicOperations(model);
  }
  resultTakenExactlyOnce();
  abandonedReadiness();
  pollBudgetAndDeadline();
  publicLatestAtExpiry();
  powerLossDuringOneShot(false);
  powerLossDuringOneShot(true);
  endDiscardsTrigger();
  lastCallbackEvidence();
  allocationFreeLifecycle();
}
