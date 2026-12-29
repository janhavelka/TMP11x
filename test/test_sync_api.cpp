#include "TMP11x/TMP11x.h"
#include "TMP11x/Temperature.h"
#include "read_temperature.h"
#include "support/FakeTmp11xDevice.h"

#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <vector>

namespace {

using namespace ::TMP11x;
using namespace ::TMP11x::test;
using Device = ::TMP11x::TMP11x;

#define CHECK(condition)                                                    \
  do {                                                                      \
    if (!(condition)) {                                                     \
      std::fprintf(stderr, "%s:%d: %s\n", __func__, __LINE__, #condition);   \
      std::exit(EXIT_FAILURE);                                              \
    }                                                                       \
  } while (false)

struct Clock {
  std::uint32_t tick = 0xFFFFF000u;
  unsigned calls = 0;
  bool advance = true;
  static std::uint32_t now(void* user) {
    auto& clock = *static_cast<Clock*>(user);
    ++clock.calls;
    return clock.advance ? clock.tick++ : clock.tick;
  }
};

struct Fixture {
  explicit Fixture(Model model) : chip(model), hasOffset(model != Model::TMP116 && model != Model::TMP116N) {
    config.model = model;
    config.i2cAddress = 0x49;
    config.i2cWrite = FakeTmp11xBus::write;
    config.i2cWriteRead = FakeTmp11xBus::writeRead;
    config.i2cUser = &bus;
    config.nowMs = Clock::now;
    config.timeUser = &clock;
    config.gpioUser = &chip;
    config.settings.averaging = Averaging::SAMPLES_1;
    chip.words[0x0F] = hasOffset ? 0xB117 : 0x1116;
    chip.words[7] = 0x1234;  // Preserved calibration on capable devices, EEPROM3 otherwise.
    CHECK(bus.attach(config.i2cAddress, chip));
  }

  void begin() {
    CHECK(device.begin(config).ok());
    bus.trace.clear();
  }

  FakeTmp11xDevice chip;
  FakeTmp11xBus bus;
  Config config;
  Device device;
  Clock clock;
  bool hasOffset;
};

void sameSettings(const SensorSettings& actual, const SensorSettings& expected) {
  CHECK(actual.mode == expected.mode && actual.cycle == expected.cycle && actual.averaging == expected.averaging);
  CHECK(actual.alertMode == expected.alertMode && actual.polarity == expected.polarity);
  CHECK(actual.pinFunction == expected.pinFunction && actual.managedOffsetCounts == expected.managedOffsetCounts);
  CHECK(actual.limits.lowCounts == expected.limits.lowCounts && actual.limits.highCounts == expected.limits.highCounts);
}

void sameSample(const Sample& actual, const Sample& expected) {
  CHECK(actual.raw == expected.raw && actual.counts == expected.counts && actual.celsius == expected.celsius);
  CHECK(actual.timestampValid == expected.timestampValid && actual.observedAtMs == expected.observedAtMs);
  CHECK(actual.acquisitionKind == expected.acquisitionKind && actual.freshConversion == expected.freshConversion);
  CHECK(actual.profileGeneration == expected.profileGeneration && actual.configTrust == expected.configTrust);
  CHECK(actual.offset.state == expected.offset.state && actual.offset.countsValid == expected.offset.countsValid);
  CHECK(actual.offset.counts == expected.offset.counts);
}

void checkCached(const Fixture& f, const Sample& expected) {
  const auto calls = f.clock.calls;
  const auto transfers = f.bus.trace.size();
  const auto health = f.device.healthSnapshot();
  Sample copy{};
  CHECK(f.device.getLastSample(copy).ok());
  sameSample(copy, expected);
  CHECK(f.clock.calls == calls && f.bus.trace.size() == transfers);
  CHECK(f.device.healthSnapshot().totalSuccess == health.totalSuccess);
  CHECK(f.device.healthSnapshot().totalFailures == health.totalFailures);
}

void emptyCache(const Fixture& f) {
  Sample sentinel;
  sentinel.raw = 0xBCDE;
  sentinel.timestampValid = true;
  auto out = sentinel;
  std::uint32_t age = 123;
  const auto calls = f.clock.calls;
  const auto transfers = f.bus.trace.size();
  CHECK(f.device.getLastSample(out).is(Err::MEASUREMENT_NOT_READY));
  sameSample(out, sentinel);
  CHECK(f.device.getLastSampleAgeMs(age).is(Err::MEASUREMENT_NOT_READY));
  CHECK(age == 123 && f.clock.calls == calls && f.bus.trace.size() == transfers);
}

void immutableBinding(Model model) {
  Fixture f{model}, other{model};
  CHECK(f.device.configure(f.config).is(Err::NOT_BOUND));
  CHECK(f.device.bind(f.config).ok());
  CHECK(f.device.configure(f.config).is(Err::NOT_INITIALIZED));
  CHECK(f.bus.trace.empty() && f.clock.calls == 0);
  f.begin();
  CHECK(f.device.verifyConfiguration().ok());
  const auto before = f.device.getSettingsSnapshot();
  const auto calls = f.clock.calls;
  f.bus.trace.clear();
  // Every replacement is a separately valid binding field.
  using Change = void (*)(Config&, Fixture&);
  const Change changes[]{
      [](Config& c, Fixture&) { c.model = c.model == Model::TMP117 ? Model::TMP119 : Model::TMP117; },
      [](Config& c, Fixture&) { c.i2cAddress = 0x4B; },
      [](Config& c, Fixture&) {
        c.i2cWrite = [](std::uint8_t, const std::uint8_t*, std::size_t, std::uint32_t, void*) {
          return Status::Error(Err::I2C_TIMEOUT, "unexpected write");
        };
      },
      [](Config& c, Fixture&) {
        c.i2cWriteRead = [](std::uint8_t, const std::uint8_t*, std::size_t, std::uint8_t*, std::size_t,
                            std::uint32_t, void*) { return Status::Error(Err::I2C_TIMEOUT, "unexpected read"); };
      },
      [](Config& c, Fixture& alt) { c.i2cUser = &alt.bus; },
      [](Config& c, Fixture&) { c.i2cReceive = FakeTmp11xBus::receive; },
      [](Config& c, Fixture&) { c.receiveScope = ReceiveScope::ALERT_RESPONSE_ONLY; },
      [](Config& c, Fixture&) { c.i2cGeneralCall = FakeTmp11xBus::generalCall; },
      [](Config& c, Fixture&) { c.i2cScratchWrite = FakeTmp11xBus::write; },
      [](Config& c, Fixture&) { c.i2cSessionWrite = FakeTmp11xBus::write; },
      [](Config& c, Fixture&) { ++c.i2cTimeoutMs; },
      [](Config& c, Fixture&) { ++c.operationTimeoutMs; },
      [](Config& c, Fixture&) { c.nowMs = [](void* user) { return Clock::now(user); }; },
      [](Config& c, Fixture& alt) { c.timeUser = &alt.clock; },
      [](Config& c, Fixture&) { ++c.clockResolutionMs; },
      [](Config& c, Fixture&) {
        c.readAlertPin = [](bool&, void*) { return Status::Error(Err::UNSUPPORTED, "unexpected GPIO read"); };
      },
      [](Config& c, Fixture& alt) { c.gpioUser = &alt.chip; },
      [](Config& c, Fixture&) { ++c.offlineThreshold; }};
  for (const auto change : changes) {
    auto candidate = f.config;
    candidate.settings.mode = Mode::SHUTDOWN;
    change(candidate, other);
    CHECK(f.device.configure(candidate).is(Err::INVALID_CONFIG));
    const auto after = f.device.getSettingsSnapshot();
    sameSettings(after.desired, before.desired);
    CHECK(f.device.isInitialized() && after.trust == ConfigTrust::VERIFIED);
    CHECK(after.verifiedGeneration == before.verifiedGeneration && after.verifiedAtMs == before.verifiedAtMs);
    CHECK(after.config && after.config->raw == before.config->raw);
    CHECK(after.low && after.low->raw == before.low->raw && after.high && after.high->raw == before.high->raw);
    CHECK(after.offset.has_value() == before.offset.has_value());
    if (after.offset) {
      CHECK(after.offset->raw == before.offset->raw && after.offset->observedAtMs == before.offset->observedAtMs);
    }
    CHECK(after.verificationReads == before.verificationReads);
    CHECK(f.bus.trace.empty() && other.bus.trace.empty() && f.clock.calls == calls && other.clock.calls == 0);
  }
  CHECK(f.device.configure(f.config).ok());
}

void retainedRefusal(Fixture& f, Err expected = Err::MEASUREMENT_NOT_READY) {
  const auto transfers = f.bus.trace.size();
  const auto calls = f.clock.calls;
  const auto health = f.device.healthSnapshot();
  Sample sentinel;
  sentinel.raw = 0xBEEF;
  auto out = sentinel;
  CHECK(f.device.readRetainedTemperature(out).is(expected));
  sameSample(out, sentinel);
  CHECK(f.bus.trace.size() == transfers && f.clock.calls == calls);
  CHECK(f.device.healthSnapshot().totalSuccess == health.totalSuccess);
  CHECK(f.device.healthSnapshot().totalFailures == health.totalFailures);
}

void retainedTemperature(Model model) {
  Fixture f{model};
  Sample sample;
  retainedRefusal(f, Err::NOT_BOUND);
  CHECK(!f.config.i2cReceive);
  f.begin();
  CHECK(f.device.readLatest(sample).ok());
  retainedRefusal(f, Err::UNSUPPORTED);

  f.config.i2cReceive = FakeTmp11xBus::receive;
  f.config.i2cTimeoutMs = 37;
  f.config.receiveScope = static_cast<ReceiveScope>(255);
  CHECK(f.device.bind(f.config).is(Err::INVALID_CONFIG));
  f.config.receiveScope = ReceiveScope::ALERT_RESPONSE_ONLY;
  f.begin();
  CHECK(f.device.readLatest(sample).ok());
  retainedRefusal(f, Err::UNSUPPORTED);
  f.config.receiveScope = ReceiveScope::RETAINED_TEMP_ONLY;
  f.bus.allowRetainedTemperature = true;
  f.begin();
  retainedRefusal(f);
  f.chip.words[0] = 0x0C80;
  CHECK(f.device.readLatest(sample).ok() && sample.celsius == 25.0);
  CHECK(f.bus.trace.size() == 1 && f.bus.trace[0].combinedRead);
  CHECK(f.bus.trace[0].tx == std::vector<std::uint8_t>{0x00});
  const auto generation = sample.profileGeneration;
  const auto successes = f.device.healthSnapshot().totalSuccess;
  for (unsigned i = 0; i < 2; ++i) {
    f.chip.words[0] = 0xFF80 + i;
    f.chip.words[1] |= 0xE000;
    const auto now = f.clock.tick;
    CHECK(f.device.readRetainedTemperature(sample).ok());
    CHECK(f.bus.trace.size() == 2 + i);
    const auto& frame = f.bus.trace.back();
    CHECK(frame.address == 0x49 && !frame.combinedRead && frame.txLen == 0 && frame.tx.empty());
    CHECK(frame.timeoutMs == 37 && frame.rxLen == 2 && frame.rx.size() == 2);
    CHECK(frame.rx[0] == 0xFF && frame.rx[1] == 0x80 + i);
    CHECK(f.chip.words[1] == 0xC200 && !f.device.getSettingsSnapshot().readyPending);
    CHECK(sample.raw == 0xFF80 + i && sample.counts == -128 + static_cast<int>(i));
    CHECK(sample.celsius == -1.0 + i / 128.0 && sample.timestampValid && sample.observedAtMs == now);
    CHECK(sample.acquisitionKind == ReadKind::LATEST && !sample.freshConversion);
    CHECK(sample.profileGeneration == generation && sample.configTrust == ConfigTrust::VERIFIED);
    CHECK(sample.offset.state == (f.hasOffset ? OffsetState::UNKNOWN : OffsetState::UNAVAILABLE));
    CHECK(f.device.healthSnapshot().totalSuccess == successes + i + 1);
    checkCached(f, sample);
  }
  // An ordinary read still sends its own pointer. A fresh acquisition can also prime retention.
  CHECK(f.device.readLatest(sample).ok() && f.bus.trace.back().combinedRead);
  f.chip.words[1] |= 0x2000;
  CHECK(f.device.tryReadFresh(sample).ok() && sample.freshConversion);
  CHECK(f.device.readRetainedTemperature(sample).ok() && !sample.freshConversion);
  CHECK(f.device.getAlertStatus().pendingHigh && f.device.getAlertStatus().pendingLow);
  f.chip.words[1] ^= 0x0004;
  ConfigurationObservation observation;
  CHECK(f.device.readConfiguration(observation).ok() && f.device.configTrust() == ConfigTrust::DIRTY);
  retainedRefusal(f);
  CHECK(f.device.readLatest(sample).ok());
  CHECK(f.device.readRetainedTemperature(sample).ok());
  CHECK(sample.configTrust == ConfigTrust::DIRTY && !sample.freshConversion);
}

void retainedFailures(Model model) {
  Fixture f{model};
  f.config.i2cReceive = FakeTmp11xBus::receive;
  f.bus.allowRetainedTemperature = true;
  f.begin();
  for (const bool consume : {false, true}) {
    for (const std::size_t count : {0u, 1u, 2u}) {
      Sample prior;
      f.chip.words[0] = 0x0100;
      CHECK(f.device.readLatest(prior).ok());
      const auto failures = f.device.healthSnapshot().totalFailures;
      const auto before = f.bus.trace.size();
      f.chip.words[0] = 0xF123;
      f.chip.words[1] |= 0xA000;
      const auto error = count == 2 ? Err::I2C_TIMEOUT : Err::I2C_SHORT_TRANSFER;
      f.bus.script.push_back({Status::Error(error, "receive fault", 42), count, consume});
      Sample out;
      out.raw = 0xBEEF;
      const auto status = f.device.readRetainedTemperature(out);
      CHECK(status.is(error) && status.detail == 42 && out.raw == 0xBEEF);
      CHECK(f.bus.trace.size() == before + 1 && f.bus.trace.back().tx.empty());
      CHECK(f.bus.trace.back().rx.size() == count && f.device.healthSnapshot().totalFailures == failures + 1);
      CHECK(f.chip.words[1] == (consume ? 0x8200 : 0xA200));
      checkCached(f, prior);
      retainedRefusal(f);
      // The next READY cannot be attributed across the possible destructive read.
      f.chip.words[1] |= 0x2000;
      ConfigurationObservation config;
      CHECK(f.device.readConfiguration(config).ok() && config.dataReady);
      CHECK(!f.device.getSettingsSnapshot().readyPending && f.device.getAlertStatus().pendingHigh);
    }
  }

  // A malformed adapter reports OK but supplies only the MSB.
  f.config.i2cReceive = [](std::uint8_t, std::uint8_t* rx, std::size_t, std::size_t& received,
                           std::uint32_t, void*) {
    rx[0] = 0xFF;
    received = 1;
    return Status::Ok();
  };
  f.begin();
  Sample prior, out;
  CHECK(f.device.readLatest(prior).ok());
  CHECK(f.device.readRetainedTemperature(out).is(Err::I2C_SHORT_TRANSFER));
  CHECK(f.device.healthSnapshot().totalFailures == 1);
  checkCached(f, prior);
  retainedRefusal(f);
}

void retainedInvalidation(Model model) {
  Fixture f{model};
  f.config.i2cReceive = FakeTmp11xBus::receive;
  f.bus.allowRetainedTemperature = true;
  f.begin();
  Sample sample;
  const auto prime = [&] { CHECK(f.device.readLatest(sample).ok()); };
  prime();
  f.device.invalidateRetainedPointer();  // Route switched away and back.
  retainedRefusal(f);
  CHECK(f.device.configTrust() == ConfigTrust::VERIFIED);
  for (const std::uint8_t pointer : {0x00, 0x01, 0x04, 0x07, 0x0F}) {
    prime();
    RegisterObservation word;
    CHECK(f.device.readRegister(pointer, word).ok());
    retainedRefusal(f);
  }
  prime();
  RegisterSnapshot dump;
  CHECK(f.device.readRegisterSnapshot(dump).ok());
  retainedRefusal(f);
  prime();
  f.bus.script.resize(2);  // ID and TEMP succeed before a short CONFIG.
  f.bus.script.push_back({Status::Ok(), 1});
  CHECK(f.device.readRegisterSnapshot(dump).is(Err::I2C_SHORT_TRANSFER) && dump.wordCount == 2);
  retainedRefusal(f);
  prime();
  EepromSnapshot shadows;
  CHECK(f.device.readEepromSnapshot(shadows).ok());
  retainedRefusal(f);
  prime();
  f.bus.script.push_back({Status::Error(Err::I2C_NACK_ADDR, "probe failed")});
  CHECK(f.device.probe().is(Err::I2C_NACK_ADDR));
  retainedRefusal(f);
  prime();
  f.bus.script.push_back({Status::Ok(), 1});
  CHECK(f.device.readLatest(sample).is(Err::I2C_SHORT_TRANSFER));
  retainedRefusal(f);
  prime();
  Limits limits;
  CHECK(f.device.readLimits(limits).ok());
  retainedRefusal(f);
  prime();
  CHECK(f.device.setMode(Mode::SHUTDOWN).ok());
  retainedRefusal(f);
  prime();
  TriggerResult trigger;
  CHECK(f.device.triggerOneShot(trigger).ok() && trigger.acknowledged);
  retainedRefusal(f);
  prime();
  CHECK(f.device.readRetainedTemperature(sample).ok());
  if (f.hasOffset) {
    // The fixture preserves MOD=11 across this reset. Prior trigger ownership is gone.
    CHECK((f.chip.words[1] & 0x0C00) == 0x0C00);
    CHECK(f.device.reset().is(Err::CONFIG_MISMATCH));
    retainedRefusal(f, Err::NOT_INITIALIZED);
    CHECK(f.device.recover().ok());
    retainedRefusal(f);
    prime();
    CHECK(f.device.reset().ok());
    retainedRefusal(f, Err::NOT_INITIALIZED);
    CHECK(f.device.recover().ok());
  } else {
    CHECK(f.device.reset().is(Err::UNSUPPORTED));
    CHECK(f.device.readRetainedTemperature(sample).ok());  // No transfer on refusal.
  }
  prime();
  Device alias;
  CHECK(alias.bind(f.config).ok());
  RegisterObservation word;
  CHECK(alias.readRegister(0x04, word).ok() && f.chip.selectedPointer == 0x04);
  CHECK(f.device.invalidateDeviceState().ok());  // Owner reports foreign access through an alias.
  retainedRefusal(f, Err::NOT_INITIALIZED);
  f.begin();
  prime();
  f.chip.loadProgrammedStartup(f.chip.words);
  CHECK(f.device.invalidateDeviceState().ok());  // Power cycle, hardware pointer now zero.
  retainedRefusal(f, Err::NOT_INITIALIZED);
  CHECK(f.device.recover().ok());
  retainedRefusal(f);
  prime();
  CHECK(f.device.bind(f.config).ok());
  retainedRefusal(f, Err::NOT_INITIALIZED);
  CHECK(f.device.begin().ok());
  retainedRefusal(f);
  prime();
  CHECK(f.device.end().ok());
  retainedRefusal(f, Err::NOT_INITIALIZED);
  CHECK(f.device.unbind().ok());
  retainedRefusal(f, Err::NOT_BOUND);
}

void retainedJobBoundary(Model model) {
  Fixture f{model};
  f.config.i2cReceive = FakeTmp11xBus::receive;
  f.bus.allowRetainedTemperature = true;
  f.begin();
  auto changed = f.config;
  changed.i2cReceive = nullptr;
  OperationToken token;
  CHECK(f.device.startConfigure(changed, 0, 100, token).is(Err::INVALID_CONFIG));
  CHECK(f.bus.trace.empty());
  for (const bool expired : {false, true}) {
    CHECK(f.device.startRead(ReadKind::LATEST, 0, expired ? 5 : 50, token).inProgress());
    retainedRefusal(f, Err::BUSY);
    const auto expected = expired ? Err::OPERATION_TIMEOUT : Err::OK;
    CHECK(f.device.poll(0, 1).is(expected));
    retainedRefusal(f, Err::BUSY);
    OperationResult result;
    CHECK(f.device.takeResult(token, result).ok() && result.status.is(expected));
    CHECK(result.lastRead && result.lastRead->pointer == 0 && result.sample.has_value() == !expired);
    Sample sample;
    if (expired) retainedRefusal(f);
    else CHECK(f.device.readRetainedTemperature(sample).ok());
  }
  CHECK(f.device.startRead(ReadKind::LATEST, 0, 50, token).inProgress());
  CHECK(f.device.poll(0, 1).ok());
  const auto count = f.bus.trace.size();
  f.device.invalidateRetainedPointer();  // Route changed while the terminal result was pending.
  OperationResult result;
  CHECK(f.device.takeResult(token, result).ok() && result.sample);
  CHECK(f.bus.trace.size() == count);
  retainedRefusal(f);
}

void fullProfileRecovery(Model model) {
  Fixture f{model};
  f.begin();
  const auto before = f.device.getSettingsSnapshot();
  auto candidate = f.config;
  auto& target = candidate.settings;
  target.mode = Mode::SHUTDOWN;
  target.cycle = Cycle::CODE_3;
  target.averaging = Averaging::SAMPLES_32;
  target.alertMode = AlertMode::THERM;
  target.polarity = Polarity::ACTIVE_HIGH;
  target.pinFunction = PinFunction::DATA_READY;
  target.limits = {-256, 384};
  target.managedOffsetCounts = 0;
  if (!f.hasOffset) {
    CHECK(f.device.configure(candidate).is(Err::UNSUPPORTED));
    CHECK(f.device.setTemperatureOffset(0.0).is(Err::UNSUPPORTED) && f.bus.trace.empty());
    target.managedOffsetCounts.reset();
  } else {
    target.managedOffsetCounts = -32;
  }

  ++f.chip.words[3];
  CHECK(f.device.configure(candidate).is(Err::CONFIG_MISMATCH));
  for (const auto& frame : f.bus.trace) CHECK(frame.combinedRead);
  const auto drift = f.device.getSettingsSnapshot();
  CHECK(drift.trust == ConfigTrust::DIRTY && drift.low && drift.low->raw == f.chip.words[3]);
  sameSettings(drift.desired, before.desired);
  CHECK(f.device.recover().ok());
  f.bus.trace.clear();
  // ID, EEPROM_UL, CONFIG, LOW, HIGH all succeed. Fail the first write.
  f.bus.script.resize(5);
  TransferOutcome ambiguous;
  ambiguous.status = Status::Error(Err::I2C_TIMEOUT, "ambiguous shutdown");
  ambiguous.failedWriteWord = 0x0400;
  f.bus.script.push_back(ambiguous);
  CHECK(f.device.configure(candidate).is(Err::I2C_TIMEOUT));
  CHECK(f.bus.trace.size() == 6 && !f.bus.trace.back().combinedRead && f.bus.trace.back().tx[0] == 1);
  const auto dirty = f.device.getSettingsSnapshot();
  sameSettings(dirty.desired, target);
  CHECK(dirty.trust == ConfigTrust::DIRTY && dirty.dirtyReason == DirtyReason::AMBIGUOUS_WRITE);
  CHECK(!dirty.config && dirty.verificationReads == 0);

  CHECK(f.device.recover().ok() && f.device.verifyConfiguration().ok());
  const auto restored = f.device.getSettingsSnapshot();
  sameSettings(restored.desired, target);
  CHECK(restored.trust == ConfigTrust::VERIFIED && restored.verifiedGeneration > dirty.verifiedGeneration);
  CHECK(restored.config && restored.config->raw == 0x05DC && f.chip.words[1] == 0x05DC);
  CHECK(restored.low && restored.low->counts == -256 && f.chip.words[3] == 0xFF00);
  CHECK(restored.high && restored.high->counts == 384 && f.chip.words[2] == 0x0180);
  CHECK(restored.verificationReads == (f.hasOffset ? 15 : 7));
  if (f.hasOffset) {
    CHECK(restored.offset && restored.offset->counts == -32 && f.chip.words[7] == 0xFFE0);
    f.bus.trace.clear();
    target.managedOffsetCounts.reset();
    CHECK(f.device.configure(candidate).ok());
    CHECK(f.device.recover().ok());
    for (const auto& frame : f.bus.trace) CHECK(frame.combinedRead || frame.tx[0] != 7);
    const auto released = f.device.getSettingsSnapshot();
    CHECK(!released.desired.managedOffsetCounts && released.offset && released.offset->counts == -32);
    CHECK(f.chip.words[7] == 0xFFE0);
  } else {
    CHECK(!restored.offset && f.chip.words[7] == 0x1234);
    for (const auto& frame : f.bus.trace) CHECK(frame.tx[0] != 7);
  }

  // Change every steady CONFIG selector and both limits together. On capable
  // models take ownership of a new offset in the same successful configure.
  target = f.config.settings;
  target.limits = {-640, 3200};
  if (f.hasOffset) target.managedOffsetCounts = 64;
  CHECK(f.device.configure(candidate).ok());
  const auto configured = f.device.getSettingsSnapshot();
  sameSettings(configured.desired, target);
  CHECK(configured.trust == ConfigTrust::VERIFIED && configured.config && configured.config->raw == 0x0200);
  CHECK(configured.low && configured.low->counts == -640 && configured.high && configured.high->counts == 3200);
  if (f.hasOffset) CHECK(configured.offset && configured.offset->counts == 64 && f.chip.words[7] == 64);
  else CHECK(!configured.offset && f.chip.words[7] == 0x1234);
}

void cacheAgeAndLifetime(Model model) {
  Fixture f{model};
  emptyCache(f);
  CHECK(f.device.bind(f.config).ok());
  emptyCache(f);
  f.chip.words[0] = 0x0100;
  Sample sample;
  CHECK(tmp11x_example::initializeAndReadLatest(f.device, f.config, sample).ok());
  CHECK(sample.raw == 0x0100 && sample.celsius == 2.0 && sample.acquisitionKind == ReadKind::LATEST);
  CHECK(!sample.freshConversion && sample.configTrust == ConfigTrust::VERIFIED && sample.timestampValid);
  CHECK(f.bus.trace.back().combinedRead && f.bus.trace.back().tx[0] == 0);
  checkCached(f, sample);
  f.bus.trace.clear();
  double scalar = 0.0;
  CHECK(f.device.readTemperature(scalar).ok() && scalar == 2.0);
  CHECK(f.bus.trace.size() == 1 && f.bus.trace.front().combinedRead && f.bus.trace.front().tx[0] == 0);
  f.bus.trace.clear();
  f.clock.tick = 0xFFFFFFFEu;
  f.clock.advance = false;
  f.chip.words[0] = 0xFB00;
  CHECK(f.device.readLatest(sample).ok());
  CHECK(sample.timestampValid && sample.observedAtMs == 0xFFFFFFFEu && sample.celsius == -10.0);
  std::uint32_t age = 7;
  auto calls = f.clock.calls;
  CHECK(f.device.getLastSampleAgeMs(age).ok() && age == 0);
  f.clock.tick = 1;
  CHECK(f.device.getLastSampleAgeMs(age).ok() && age == 3);
  CHECK(f.clock.calls == calls + 2 && f.bus.trace.size() == 1);
  auto bad = f.config;
  bad.i2cWrite = nullptr;
  CHECK(f.device.bind(bad).is(Err::INVALID_CONFIG));
  checkCached(f, sample);
  f.bus.script.push_back({Status::Error(Err::I2C_TIMEOUT, "failed TEMP")});
  Sample output;
  CHECK(f.device.readLatest(output).is(Err::I2C_TIMEOUT));
  checkCached(f, sample);
  f.clock.advance = true;
  CHECK(f.device.bind(f.config).ok());
  emptyCache(f);
  f.clock.tick = 0xFFFFF000u;  // New binding epoch.
  CHECK(f.device.begin().ok());
  f.clock.tick = 0;
  f.clock.advance = false;
  CHECK(f.device.readLatest(output).ok() && output.timestampValid && output.observedAtMs == 0);
  CHECK(f.device.getLastSampleAgeMs(age).ok() && age == 0);
  f.clock.advance = true;
  CHECK(f.device.end().ok());
  emptyCache(f);
  CHECK(f.device.begin().ok() && f.device.readLatest(output).ok() && f.device.unbind().ok());
  emptyCache(f);
}

void pacedFreshRead(Model model) {
  Fixture f{model};
  f.config.settings.cycle = Cycle::CODE_0;  // 15.5 ms nominal, AVG 1.
  f.config.i2cTimeoutMs = 2;
  f.begin();
  f.clock.advance = false;
  f.clock.tick = 0xFFFFFFF0u;
  Sample sample;
  CHECK(f.device.readLatest(sample).ok());
  f.bus.trace.clear();
  unsigned waits = 0;
  const auto wait = [&](std::uint32_t ms) {
    CHECK(ms == (waits ? 5u : 16u));
    CHECK(f.bus.trace.size() == waits * 2);
    f.clock.tick += ms;
    if (++waits == 3) CHECK(f.chip.addContinuousConversion(320));
  };
  CHECK(tmp11x_example::readNextFresh(f.device, f.config, 40, wait, sample).ok());
  CHECK(waits == 3 && sample.freshConversion && sample.counts == 320 + (f.hasOffset ? 0x1234 : 0));
  CHECK(sample.timestampValid && sample.observedAtMs == 10);
  CHECK(f.bus.trace.size() == 7);
  for (std::size_t i = 0; i < f.bus.trace.size(); ++i) {
    const auto& frame = f.bus.trace[i];
    CHECK(frame.combinedRead && frame.tx[0] == (i == 6 ? 0 : (i % 2 ? 1 : 4)));
  }

  const auto saved = sample;
  f.bus.trace.clear();
  waits = 0;
  // Two checks fit. There is no room for a third check or another wait.
  CHECK(tmp11x_example::readNextFresh(f.device, f.config, 30, wait, sample).is(Err::OPERATION_TIMEOUT));
  CHECK(waits == 2 && f.bus.trace.size() == 4);
  sameSample(sample, saved);
  checkCached(f, saved);

  f.bus.trace.clear();
  const auto late = [&](std::uint32_t) { f.clock.tick += 40; };
  CHECK(tmp11x_example::readNextFresh(f.device, f.config, 40, late, sample).is(Err::OPERATION_TIMEOUT));
  const auto stalled = [](std::uint32_t) {};
  CHECK(tmp11x_example::readNextFresh(f.device, f.config, 40, stalled, sample).is(Err::WORK_LIMIT));
  CHECK(tmp11x_example::readNextFresh(f.device, f.config, 0, wait, sample).is(Err::INVALID_PARAM));
  CHECK(f.bus.trace.empty());
  waits = 0;
  f.bus.script.push_back({Status::Error(Err::I2C_NACK_ADDR, "guard refused")});
  CHECK(tmp11x_example::readNextFresh(f.device, f.config, 40, wait, sample).is(Err::I2C_NACK_ADDR));
  CHECK(waits == 1 && f.bus.trace.size() == 1);
  sameSample(sample, saved);
}

void historicalFreshSample(Model model) {
  Fixture f{model};
  if (f.hasOffset) f.config.settings.managedOffsetCounts = -64;
  f.begin();
  CHECK(f.chip.addContinuousConversion(640));
  Sample previous;
  CHECK(f.device.tryReadFresh(previous).ok());
  CHECK(f.chip.addContinuousConversion(-128));
  f.chip.words[1] |= 0x8000;
  ConfigurationObservation observed;
  CHECK(f.device.readConfiguration(observed).ok() && observed.dataReady && observed.high);
  CHECK(f.device.getAlertStatus().pendingHigh && !(f.chip.words[1] & 0xA000));
  checkCached(f, previous);
  CHECK(f.device.getAlertStatus().pendingHigh);
  Sample fresh;
  // CONFIG already acknowledged DATA_READY. Cache inspection must preserve its retained evidence.
  CHECK(f.device.readFreshBlocking(fresh, 100).ok());
  CHECK(fresh.freshConversion && fresh.acquisitionKind == ReadKind::CONTINUOUS_FRESH);
  CHECK(fresh.configTrust == ConfigTrust::VERIFIED && fresh.counts == (f.hasOffset ? -192 : -128));
  CHECK(fresh.offset.state == (f.hasOffset ? OffsetState::VERIFIED_MANAGED : OffsetState::UNAVAILABLE));
  CHECK(fresh.offset.countsValid == f.hasOffset && fresh.offset.counts == (f.hasOffset ? -64 : 0));

  auto candidate = f.config;
  candidate.settings.mode = Mode::SHUTDOWN;
  CHECK(f.device.configure(candidate).ok());
  CHECK(f.device.getSettingsSnapshot().verifiedGeneration != fresh.profileGeneration);
  checkCached(f, fresh);
  ++f.chip.words[2];
  CHECK(f.device.verifyConfiguration().is(Err::CONFIG_MISMATCH));
  checkCached(f, fresh);
  CHECK(f.device.invalidateDeviceState().ok());
  CHECK(!f.device.isInitialized() && f.device.getSettingsSnapshot().trust == ConfigTrust::UNKNOWN);
  checkCached(f, fresh);

  CHECK(f.device.recover().ok());
  if (f.hasOffset) {
    const auto generation = f.device.getSettingsSnapshot().verifiedGeneration;
    CHECK(generation != fresh.profileGeneration);
    CHECK(f.device.reset().ok() && !f.device.isInitialized());
    CHECK(f.device.getSettingsSnapshot().verifiedGeneration == generation);
    checkCached(f, fresh);
  }

  // A caller can still hold a fresh sample when a new history reuses its generation.
  CHECK(f.device.end().ok() && f.device.begin().ok());
  CHECK(f.device.isInitialized() && f.device.configTrust() == ConfigTrust::VERIFIED);
  CHECK(f.device.getSettingsSnapshot().verifiedGeneration == fresh.profileGeneration);
  auto saved = fresh;
  CHECK(f.device.getLastSample(saved).is(Err::MEASUREMENT_NOT_READY));
  sameSample(saved, fresh);

  f.chip.words[0] = 0x0100;
  double scalar = 100.0;
  f.bus.trace.clear();
  CHECK(f.device.readTemperature(scalar).ok() && scalar == 2.0);
  Sample latest;
  CHECK(f.device.readLatest(latest).ok() && latest.acquisitionKind == ReadKind::LATEST && !latest.freshConversion);
  CHECK(latest.raw == 0x0100 && latest.celsius == scalar);
  CHECK(f.bus.trace.size() == 2);
  for (const auto& frame : f.bus.trace) CHECK(frame.combinedRead && frame.tx[0] == 0);
  if (f.hasOffset) {
    CHECK(f.device.reset().ok() && !f.device.isInitialized());
    CHECK(f.device.getSettingsSnapshot().verifiedGeneration == latest.profileGeneration);
  }
  checkCached(f, latest);
}

}  // namespace

int main() {
  CHECK(temperature::celsiusToFahrenheit(-40.0) == -40.0 && temperature::fahrenheitToCelsius(-40.0) == -40.0);
  CHECK(temperature::celsiusToFahrenheit(0.0) == 32.0 && temperature::fahrenheitToCelsius(32.0) == 0.0);
  for (const auto model : {Model::TMP116, Model::TMP116N, Model::TMP117, Model::TMP117M, Model::TMP117N,
                           Model::TMP119}) {
    immutableBinding(model);
    retainedTemperature(model);
    retainedFailures(model);
    retainedInvalidation(model);
    retainedJobBoundary(model);
    fullProfileRecovery(model);
    cacheAgeAndLifetime(model);
    pacedFreshRead(model);
    historicalFreshSample(model);
  }
}
