#include "TMP11x/TMP11x.h"
#include "support/FakeTmp11xDevice.h"

#include <cstdio>
#include <cstdlib>

namespace {

using namespace ::TMP11x;
using namespace ::TMP11x::test;

#define CHECK(condition) do { if (!(condition)) { \
  std::fprintf(stderr, "%s:%d: %s\n", __func__, __LINE__, #condition); \
  std::exit(EXIT_FAILURE); \
} } while (false)

constexpr std::uint8_t sequence[] = {0x0F, 0x04, 0x01, 0x02, 0x03, 0x07};

struct Fixture {
  ::TMP11x::TMP11x device;
  FakeTmp11xDevice chip;
  FakeTmp11xBus bus;
  Config binding;
  SensorSettings candidate;
  AdoptionEvidence evidence;
  OperationToken token;
  std::size_t count;
  std::uint32_t tick = 0;
  std::size_t expireAt = 0;
  bool renew = false;
  bool manualClock = false;

  explicit Fixture(Model model) : chip(model), count(model == Model::TMP116 || model == Model::TMP116N ? 5 : 6) {
    binding.model = model;
    binding.i2cAddress = 0x49;
    binding.i2cUser = &bus;
    binding.i2cWrite = FakeTmp11xBus::write;
    binding.i2cWriteRead = FakeTmp11xBus::writeRead;
    binding.timeUser = this;
    binding.nowMs = [](void* user) {
      auto& f = *static_cast<Fixture*>(user);
      if (f.renew && f.bus.trace.size() == 3) f.chip.words[1] = 0x0220;
      if (f.expireAt && f.bus.trace.size() == f.expireAt) f.tick = 1000;
      return f.manualClock ? f.tick : f.tick++;
    };
    binding.settings.mode = Mode::SHUTDOWN;
    candidate.limits = {-256, 384};
    chip.words[15] = count == 5 ? 0x1116 : 0x3117;
    chip.words[1] = 0xAA20;  // HIGH, READY, MOD=10 continuous.
    chip.words[2] = 0x0180;
    chip.words[3] = 0xFF00;
    chip.words[7] = 0xFFFE;
    CHECK(bus.attach(0x49, chip));
    CHECK(device.bind(binding).ok());
  }

  void trace(std::size_t length, const std::uint8_t* expected = sequence) const {
    if (bus.trace.size() != length) {
      std::fprintf(stderr, "Model %u at tick %u: expected %zu callbacks, saw %zu\n",
                   unsigned(binding.model), unsigned(tick), length, bus.trace.size());
    }
    CHECK(bus.trace.size() == length);
    for (std::size_t i = 0; i < length; ++i) {
      const auto& frame = bus.trace[i];
      CHECK(frame.combinedRead && frame.address == 0x49 && frame.tx.size() == 1);
      CHECK(frame.tx[0] == expected[i] && frame.rxLen == 2);
    }
  }

  void unchanged() const {
    const auto s = device.getSettingsSnapshot();
    CHECK(!device.isInitialized() && s.trust == ConfigTrust::UNKNOWN && !s.verifiedGeneration);
    CHECK(!s.affectedFields && s.dirtyReason == DirtyReason::NONE);
    CHECK(s.desired.mode == Mode::SHUTDOWN && s.desired.limits.lowCounts == -32768);
    CHECK(!s.desired.managedOffsetCounts && !evidence.liveMatch && !evidence.comparedDefaultsMatch);
  }

  void start(ReloadEvidence reload = ReloadEvidence::UNKNOWN) {
    CHECK(device.startAdopt(candidate, reload, UINT32_MAX, 1000, token).inProgress());
    const auto active = device.getOperationSnapshot();
    CHECK(active.state == OperationState::ACTIVE && active.kind == OperationKind::ADOPT);
    CHECK(active.token == token && !active.readKind && !active.writePossible);
    trace(0);
  }

  void through(std::size_t reads) {
    for (unsigned turn = 0; bus.trace.size() < reads && turn < 32; ++turn) {
      const auto before = bus.trace.size();
      CHECK(device.poll(0, 1).inProgress());
      CHECK(bus.trace.size() <= before + 1);
    }
    trace(reads);
  }

  OperationResult take(Err expected) {
    const auto calls = bus.trace.size();
    CHECK(device.poll(0, 255).is(expected));
    CHECK(device.getOperationSnapshot().state == OperationState::RESULT_PENDING);
    OperationResult result;
    CHECK(device.takeResult({}, result).is(Err::TOKEN_MISMATCH));
    CHECK(device.takeResult(token, result).ok());
    CHECK(bus.trace.size() == calls && result.callbackCount == calls);
    CHECK(result.kind == OperationKind::ADOPT && result.status.is(expected) && result.token == token);
    CHECK(result.adoption && !result.sample && !result.readKind && !result.writePossible);
    evidence = *result.adoption;
    CHECK(evidence.liveMatch == result.status.ok() && evidence.observedFlags == result.observedFlags);
    return result;
  }
};

void match(Model model) {
  Fixture f(model);
  CHECK(f.device.adopt(f.candidate, f.evidence).ok());
  f.trace(f.count);
  const auto s = f.device.getSettingsSnapshot();
  CHECK(f.device.isInitialized() && s.trust == ConfigTrust::VERIFIED && s.verifiedGeneration == 1);
  CHECK(s.desired.mode == Mode::CONTINUOUS && s.desired.limits.lowCounts == -256);
  CHECK(f.evidence.liveMatch && !f.evidence.comparedDefaultsMatch && !f.evidence.failedPointer);
  CHECK(f.evidence.config && f.evidence.config->raw == 0xAA20 && f.evidence.observedFlags == 0xA000);
  CHECK(s.verifiedAtMs == f.evidence.config->observedAtMs && f.evidence.low && f.evidence.high);
  CHECK(f.evidence.low->observedAtMs > s.verifiedAtMs && !s.desired.managedOffsetCounts);
  if (f.count == 6) CHECK(f.evidence.offset && f.evidence.offset->counts == -2);
  else CHECK(!f.evidence.offset);
  AlertStatus alerts;
  CHECK(f.device.takeAlertEvents(alerts).ok() && alerts.pendingHigh && alerts.mixedOrUnknown);
  CHECK(alerts.lastConfigSource == ConfigReadSource::ADOPTION);
  CHECK(f.device.adopt(f.candidate).is(Err::INVALID_CONFIG));
  f.trace(f.count);
  Sample sample;
  CHECK(f.device.tryReadFresh(sample).is(Err::MEASUREMENT_NOT_READY));
  CHECK(f.device.invalidateDeviceState().ok());
  f.bus.trace.clear();
  auto different = f.candidate;
  ++different.limits.lowCounts;
  CHECK(f.device.adopt(different, f.evidence).is(Err::CONFIG_MISMATCH));
  f.trace(5);
  const auto prior = f.device.getSettingsSnapshot();
  CHECK(prior.verifiedGeneration == 1 && prior.verifiedAtMs == s.verifiedAtMs);
  CHECK(prior.trust == ConfigTrust::UNKNOWN && prior.desired.limits.lowCounts == -256);
  CHECK(!f.device.isInitialized() && !prior.affectedFields && !f.evidence.liveMatch);
  f.bus.trace.clear();
  if (f.count == 6) f.candidate.managedOffsetCounts = -2;
  CHECK(f.device.adopt(f.candidate, f.evidence, ReloadEvidence::SAME_TARGET_UNCHANGED).ok());
  CHECK(f.evidence.comparedDefaultsMatch && !f.evidence.observedFlags);
  CHECK(f.device.getSettingsSnapshot().verifiedGeneration == 2);
  CHECK(f.device.getSettingsSnapshot().desired.managedOffsetCounts == f.candidate.managedOffsetCounts);
  f.trace(f.count);
  f.chip.words[1] ^= 0x0008;
  ConfigurationObservation observation;
  CHECK(f.device.readConfiguration(observation).ok() && f.device.configTrust() == ConfigTrust::DIRTY);
  f.bus.trace.clear();
  CHECK(f.device.adopt(f.candidate).is(Err::CONFIG_DIRTY));
  CHECK(f.device.isInitialized() && f.device.configTrust() == ConfigTrust::DIRTY);
  f.trace(0);
}

void failures(Model model) {
  for (std::size_t i = 0; i < 6; ++i) {
    Fixture f(model);
    if (i == f.count) break;
    f.bus.script.resize(i + 1);
    f.bus.script.back().status = Status::Error(Err::I2C_BUS, "read failed");
    f.bus.script.back().consumeOnFailure = true;
    CHECK(f.device.adopt(f.candidate, f.evidence).is(Err::I2C_BUS));
    f.trace(i + 1);
    f.unchanged();
    CHECK(f.device.healthSnapshot().totalFailures == 1 && f.evidence.failedPointer == sequence[i]);
    CHECK(f.evidence.possibleLoss == (i == 2) && f.evidence.config.has_value() == (i > 2));
    CHECK(f.evidence.high.has_value() == (i > 3) && f.evidence.low.has_value() == (i > 4));
    CHECK(!f.evidence.offset);
  }
  for (std::size_t i = 2; i < 6; ++i) {
    Fixture f(model);
    if (i == f.count) break;
    if (i == 5) f.candidate.managedOffsetCounts = 0;
    else if (i == 2) {
      f.candidate.mode = Mode::SHUTDOWN;
      f.chip.words[1] = 0x0E20;  // MOD=11 otherwise masks to the candidate.
    } else ++f.chip.words[sequence[i]];
    CHECK(f.device.adopt(f.candidate, f.evidence, ReloadEvidence::SAME_TARGET_UNCHANGED).is(Err::CONFIG_MISMATCH));
    f.trace(i + 1);
    f.unchanged();
    CHECK(f.evidence.failedPointer == sequence[i] && f.device.healthSnapshot().totalFailures == 0);
  }
  Fixture late(model);
  late.expireAt = late.count;
  CHECK(late.device.adopt(late.candidate, late.evidence).is(Err::OPERATION_TIMEOUT));
  late.trace(late.count);
  late.unchanged();
  CHECK(late.device.healthSnapshot().totalSuccess == late.count);
  CHECK(late.evidence.low && late.evidence.offset.has_value() == (late.count == 6));
}

void admission(Model model) {
  Fixture f(model);
  OperationToken token;
  CHECK(f.device.startInitialize(0, 100, token).inProgress());
  CHECK(f.device.adopt(f.candidate).is(Err::BUSY));
  CHECK(f.device.cancel().is(Err::CANCELLED));
  CHECK(f.device.adopt(f.candidate).is(Err::BUSY));
  OperationResult result;
  CHECK(f.device.takeResult(token, result).ok());
  CHECK(!result.adoption);
  const auto saved = token;
  CHECK(f.device.adopt(f.candidate, f.evidence, static_cast<ReloadEvidence>(255)).is(Err::INVALID_PARAM));
  CHECK(f.device.startAdopt(f.candidate, static_cast<ReloadEvidence>(255), 0, 100, token).is(Err::INVALID_PARAM));
  if (f.count == 5) {
    f.candidate.managedOffsetCounts = 0;
    CHECK(f.device.adopt(f.candidate).is(Err::UNSUPPORTED));
    CHECK(f.device.startAdopt(f.candidate, 0, 100, token).is(Err::UNSUPPORTED));
    f.candidate.managedOffsetCounts.reset();
  }
  f.candidate.alertMode = AlertMode::THERM;
  f.candidate.limits = {384, -256};
  CHECK(f.device.adopt(f.candidate).is(Err::INVALID_CONFIG));
  CHECK(f.device.startAdopt(f.candidate, 0, 100, token).is(Err::INVALID_CONFIG));
  CHECK(token == saved && f.device.getOperationSnapshot().state == OperationState::FREE);
  f.trace(0);
}

void crossedLiveLimits(Model model) {
  for (const bool therm : {false, true}) {
    for (const bool job : {false, true}) {
      Fixture f(model);
      f.chip.words[1] = therm ? 0x0230 : 0x0220;
      f.chip.words[2] = 0xFF00;
      f.chip.words[3] = 0x0180;
      f.candidate.alertMode = therm ? AlertMode::THERM : AlertMode::ALERT;
      // Match THIGH so the scan reaches the crossed TLOW even in therm mode.
      f.candidate.limits = therm ? Limits{-512, -256} : Limits{384, -256};
      const auto expected = therm ? Err::CONFIG_MISMATCH : Err::OK;
      if (job) {
        f.start();
        f.through(4);
        CHECK(f.device.poll(0, 255).is(expected));
        f.take(expected);
      } else {
        CHECK(f.device.adopt(f.candidate, f.evidence).is(expected));
      }
      f.trace(therm ? 5 : f.count);
      CHECK(f.evidence.high && f.evidence.high->counts == -256);
      CHECK(f.evidence.low && f.evidence.low->counts == 384);
      if (therm) {
        CHECK(f.evidence.failedPointer == 0x03 && !f.evidence.offset);
        f.unchanged();
      } else {
        CHECK(f.evidence.liveMatch && !f.evidence.failedPointer);
        CHECK(f.device.configTrust() == ConfigTrust::VERIFIED);
        CHECK(f.device.desiredSettings().limits.lowCounts == 384);
        CHECK(f.device.desiredSettings().limits.highCounts == -256);
      }
    }
  }
}

void guards(Model model) {
  Fixture f(model);
  f.chip.words[4] = 0x8000;
  CHECK(f.device.adopt(f.candidate, f.evidence).is(Err::EEPROM_UNSAFE));
  CHECK(f.evidence.failedPointer == 4);
  f.chip.words[4] = 0;
  CHECK(f.device.adopt(f.candidate).is(Err::EEPROM_UNSAFE));
  CHECK(f.device.startAdopt(f.candidate, 0, 100, f.token).is(Err::EEPROM_UNSAFE));
  f.trace(2);
  f.unchanged();

  Fixture busy(model);
  busy.chip.words[1] = 0xBE20;  // BUSY and a mismatching mode. Renew before comparing.
  busy.renew = true;
  CHECK(busy.device.adopt(busy.candidate, busy.evidence).ok());
  constexpr std::uint8_t renewed[] = {15, 4, 1, 4, 1, 2, 3, 7};
  busy.trace(busy.count + 2, renewed);
  CHECK(busy.evidence.observedFlags == 0xA000 && busy.evidence.config && busy.evidence.config->raw == 0x0220);

  Fixture retry(model);
  retry.chip.words[1] = 0xBE20;
  retry.renew = true;
  retry.manualClock = true;
  retry.start();
  CHECK(retry.device.poll(0, 1).inProgress());
  CHECK(retry.device.getOperationSnapshot().nextPollAtMs == 4u);
  retry.tick = 4;
  CHECK(retry.device.poll(0, 2).inProgress());
  retry.trace(3);
  CHECK(retry.device.getOperationSnapshot().nextPollAtMs == 6u);
  retry.tick += 2;
  CHECK(retry.device.poll(0, 255).ok());
  retry.take(Err::OK);
  retry.trace(retry.count + 2, renewed);
  CHECK(retry.evidence.observedFlags == 0xA000 && retry.evidence.config && retry.evidence.config->raw == 0x0220);

  Fixture locked(model);
  locked.chip.words[4] = 0x4000;
  locked.binding.operationTimeoutMs = 20;
  CHECK(locked.device.bind(locked.binding).ok());
  CHECK(locked.device.adopt(locked.candidate, locked.evidence).is(Err::OPERATION_TIMEOUT));
  locked.unchanged();
  CHECK(locked.bus.trace.size() > 2);
  for (std::size_t i = 1; i < locked.bus.trace.size(); ++i) {
    const auto& frame = locked.bus.trace[i];
    CHECK(frame.combinedRead && frame.address == 0x49 && frame.tx.size() == 1 && frame.tx[0] == 4);
  }

  Fixture startup(model);
  startup.binding.operationTimeoutMs = 5;  // ID completes at tick 2. First safe guard is tick 6.
  CHECK(startup.device.bind(startup.binding).ok());
  CHECK(startup.device.adopt(startup.candidate).is(Err::OPERATION_TIMEOUT));
  startup.trace(1);
  startup.unchanged();
}

void cooperativeMatch(Model model) {
  Fixture f(model);
  if (f.count == 6) f.candidate.managedOffsetCounts = -2;
  const auto expected = f.candidate;
  f.start(ReloadEvidence::SAME_TARGET_UNCHANGED);
  f.candidate = f.binding.settings;  // The slot must own its candidate.
  CHECK(f.device.poll(0, 0).inProgress());
  f.trace(0);
  f.through(f.count - 1);
  f.unchanged();
  AlertStatus alerts;
  CHECK(f.device.takeAlertEvents(alerts).ok() && alerts.pendingHigh && alerts.mixedOrUnknown);
  CHECK(f.device.poll(0, 1).ok());
  const auto result = f.take(Err::OK);
  f.trace(f.count);
  CHECK(result.lastRead && result.lastRead->pointer == sequence[f.count - 1]);
  CHECK(result.lastRead->profileGeneration == 1 && result.lastRead->trust == ConfigTrust::VERIFIED);
  CHECK(result.observedFlags == 0xA000 && result.readClearMask == 0xE000);
  CHECK(f.evidence.comparedDefaultsMatch && !f.evidence.failedPointer);
  CHECK(f.evidence.config && f.evidence.low && f.evidence.high && f.evidence.offset.has_value() == (f.count == 6));
  const auto s = f.device.getSettingsSnapshot();
  CHECK(f.device.isInitialized() && s.trust == ConfigTrust::VERIFIED && s.verifiedGeneration == 1);
  CHECK(s.verifiedAtMs == f.evidence.config->observedAtMs && s.desired.mode == expected.mode);
  CHECK(s.desired.limits.lowCounts == -256 && s.desired.managedOffsetCounts == expected.managedOffsetCounts);
  Sample sample;
  CHECK(f.device.tryReadFresh(sample).is(Err::MEASUREMENT_NOT_READY));

  CHECK(f.device.invalidateDeviceState().ok());
  f.bus.trace.clear();
  CHECK(f.device.startAdopt(expected, 0, 1000, f.token).inProgress());
  CHECK(f.device.poll(0, 255).inProgress());
  f.trace(1);  // FIRST_ACK wait parks even with callbacks left.
  f.tick += 4;
  CHECK(f.device.poll(0, 255).ok());
  f.take(Err::OK);
  f.trace(f.count);
  CHECK(!f.evidence.comparedDefaultsMatch && !f.evidence.observedFlags);
  CHECK(f.device.getSettingsSnapshot().verifiedGeneration == 2);
}

void interruptedJobs(Model model) {
  for (std::size_t stop = 0; stop < 6; ++stop) {
    for (bool cancel : {false, true}) {
      Fixture f(model);
      if (stop == f.count) return;
      auto prior = f.candidate;
      prior.mode = Mode::SHUTDOWN;
      f.chip.words[1] = 0x0620;
      CHECK(f.device.adopt(prior).ok());
      CHECK(f.device.invalidateDeviceState().ok());
      const auto before = f.device.getSettingsSnapshot();
      f.chip.words[1] = 0xAA20;
      f.bus.trace.clear();
      f.start(ReloadEvidence::SAME_TARGET_UNCHANGED);
      f.through(stop);
      f.tick += 1000;
      const auto expected = cancel ? Err::CANCELLED : Err::OPERATION_TIMEOUT;
      CHECK((cancel ? f.device.cancel() : f.device.poll(0, 0)).is(expected));
      const auto result = f.take(expected);
      f.trace(stop);
      CHECK(!f.evidence.comparedDefaultsMatch && !f.evidence.failedPointer);
      CHECK(f.evidence.config.has_value() == (stop >= 3) && f.evidence.high.has_value() == (stop >= 4));
      CHECK(f.evidence.low.has_value() == (stop >= 5) && !f.evidence.offset);
      CHECK(result.observedFlags == (stop >= 3 ? 0xA000 : 0));
      CHECK(result.lastRead.has_value() == (stop != 0));
      const auto after = f.device.getSettingsSnapshot();
      CHECK(!f.device.isInitialized() && after.trust == ConfigTrust::UNKNOWN && !after.affectedFields);
      CHECK(after.desired.mode == Mode::SHUTDOWN && after.desired.limits.lowCounts == -256);
      CHECK(after.verifiedGeneration == 1 && after.verifiedAtMs == before.verifiedAtMs);
    }
  }
}

void failedJobs(Model model) {
  Fixture incompatible(model);
  incompatible.chip.words[15] = 0;
  incompatible.start();
  CHECK(incompatible.device.poll(0, 255).is(Err::IDENTITY_MISMATCH));
  incompatible.take(Err::IDENTITY_MISMATCH);
  incompatible.trace(1);
  incompatible.unchanged();
  CHECK(incompatible.evidence.failedPointer == 15);

  Fixture mismatch(model);
  ++mismatch.candidate.limits.lowCounts;
  mismatch.start();
  mismatch.through(4);
  CHECK(mismatch.device.poll(0, 1).is(Err::CONFIG_MISMATCH));
  const auto result = mismatch.take(Err::CONFIG_MISMATCH);
  mismatch.trace(5);
  mismatch.unchanged();
  CHECK(result.lastPhysicalStatus && result.lastPhysicalStatus->ok());
  CHECK(mismatch.evidence.failedPointer == 3 && mismatch.evidence.low && !mismatch.evidence.offset);

  for (std::size_t i = 0; i < mismatch.count; ++i) {
    Fixture f(model);
    f.start();
    f.through(i);
    f.bus.script.push_back({Status::Error(Err::I2C_BUS, "failed adoption read"), 0, true});
    // The guard can still be parked after ID.
    f.tick += 4;
    CHECK(f.device.poll(0, 1).is(Err::I2C_BUS));
    const auto failed = f.take(Err::I2C_BUS);
    f.trace(i + 1);
    f.unchanged();
    CHECK(f.evidence.failedPointer == sequence[i] && f.evidence.possibleLoss == (i == 2));
    CHECK(!failed.lastRead && failed.possibleReadClearMask == (i == 2 ? 0xE000 : 0));
    CHECK(f.device.getAlertStatus().possibleLoss == (i == 2));
  }

  for (bool lateCallback : {false, true}) {
    Fixture f(model);
    f.start(ReloadEvidence::SAME_TARGET_UNCHANGED);
    f.through(f.count - 1);
    // Complete at expiry, or one tick earlier with expiry at publication.
    f.tick = lateCallback ? 998 : 997;
    CHECK(f.device.poll(0, 1).is(Err::OPERATION_TIMEOUT));
    const auto late = f.take(Err::OPERATION_TIMEOUT);
    f.trace(f.count);
    f.unchanged();
    CHECK(late.lastPhysicalStatus && late.lastPhysicalStatus->ok() && late.lastRead);
    CHECK(late.lastRead->observedAtMs == (lateCallback ? 1000u : 999u));
    CHECK(late.lastRead->trust == ConfigTrust::UNKNOWN && !late.lastRead->profileGeneration);
    CHECK(f.evidence.low && f.evidence.offset.has_value() == (f.count == 6));
  }
}

void changedRevision(Model model) {
  if (model == Model::TMP116 || model == Model::TMP116N) return;
  for (const auto kind : {OperationKind::ADOPT, OperationKind::INITIALIZE,
                          OperationKind::CONFIGURE, OperationKind::RECOVER}) {
    for (bool job : {false, true}) {
      Fixture f(model);
      if (kind == OperationKind::CONFIGURE || kind == OperationKind::RECOVER) {
        CHECK(f.device.adopt(f.candidate).ok());
      } else {
        CHECK(f.device.probe().ok());
      }
      const auto before = f.device.getSettingsSnapshot();
      const auto health = f.device.healthSnapshot();
      CHECK(f.device.identityInfo().raw == 0x3117);
      f.bus.trace.clear();
      f.chip.words[15] = 0x2117;  // Still compatible, but contradicts the previous target.
      constexpr auto reload = ReloadEvidence::SAME_TARGET_UNCHANGED;
      Status status;
      if (kind == OperationKind::ADOPT) {
        status = job ? f.device.startAdopt(f.candidate, reload, 0, 1000, f.token)
                     : f.device.adopt(f.candidate, f.evidence, reload);
      } else if (kind == OperationKind::INITIALIZE) {
        status = job ? f.device.startInitialize(0, 1000, f.token) : f.device.begin();
      } else if (kind == OperationKind::CONFIGURE) {
        status = job ? f.device.startConfigure(f.binding, 0, 1000, f.token) : f.device.configure(f.binding);
      } else {
        status = job ? f.device.startRecover(0, 1000, f.token) : f.device.recover();
      }
      if (job) {
        CHECK(status.inProgress());
        f.trace(0);
        CHECK(f.device.poll(0, 255).is(Err::INVALID_CONFIG));
        OperationResult result;
        CHECK(f.device.takeResult(f.token, result).ok());
        CHECK(result.kind == kind && result.callbackCount == 1 && !result.writePossible);
        CHECK(result.lastPhysicalStatus && result.lastPhysicalStatus->ok());
        CHECK(result.lastRead && result.lastRead->pointer == 15 && result.lastRead->raw == 0x2117);
        CHECK(result.adoption.has_value() == (kind == OperationKind::ADOPT));
        if (result.adoption) f.evidence = *result.adoption;
        status = result.status;
      }
      CHECK(status.is(Err::INVALID_CONFIG));
      f.trace(1);
      if (kind == OperationKind::ADOPT) {
        f.unchanged();
        CHECK(f.evidence.failedPointer == 15 && !f.evidence.config);
      }
      const auto id = f.device.identityInfo();
      CHECK(id.compatible && id.raw == 0x2117 && id.revision == 2);
      const auto after = f.device.getSettingsSnapshot();
      CHECK(!f.device.isInitialized() && !after.startupReady && after.trust == ConfigTrust::UNKNOWN);
      CHECK(!after.config && !after.offset && !after.low && !after.high && !after.readyPending);
      CHECK(after.desired.mode == before.desired.mode && after.verifiedGeneration == before.verifiedGeneration);
      CHECK(f.device.healthSnapshot().totalSuccess == health.totalSuccess + 1);
      CHECK(f.device.healthSnapshot().totalFailures == health.totalFailures);
    }
  }
}

void unresolvedWrite(Model model) {
  enum class Loss { INVALIDATE, PROBE, RECOVER, END };
  for (auto loss : {Loss::INVALIDATE, Loss::PROBE, Loss::RECOVER, Loss::END}) {
    Fixture f(model);
    CHECK(f.device.adopt(f.candidate).ok());
    // The first shutdown write reached the device despite the NACK. The live
    // registers now match the new target, but replay has never verified it.
    f.bus.script.resize(6);
    f.bus.script.back().status = Status::Error(Err::I2C_NACK_DATA, "ambiguous shutdown");
    f.bus.script.back().failedWriteWord = 0x0620;
    CHECK(f.device.setMode(Mode::SHUTDOWN).is(Err::I2C_NACK_DATA));
    f.candidate.mode = Mode::SHUTDOWN;
    CHECK(f.chip.words[1] == 0x0620);
    const auto dirty = f.device.getSettingsSnapshot();
    CHECK(dirty.dirtyReason == DirtyReason::AMBIGUOUS_WRITE);
    CHECK(dirty.affectedFields == static_cast<std::uint8_t>(SettingsField::CONFIG));
    f.bus.trace.clear();
    if (loss == Loss::INVALIDATE) {
      CHECK(f.device.invalidateDeviceState().ok());
    } else if (loss == Loss::END) {
      CHECK(f.device.end().ok());
    } else {
      const auto id = f.chip.words[15];
      f.chip.words[15] = 0;
      CHECK((loss == Loss::PROBE ? f.device.probe() : f.device.recover()).is(Err::IDENTITY_MISMATCH));
      f.trace(1);
      f.chip.words[15] = id;
      f.bus.trace.clear();
    }
    CHECK(!f.device.isInitialized() && f.device.configTrust() == ConfigTrust::UNKNOWN);
    CHECK(f.device.adopt(f.candidate).is(Err::CONFIG_DIRTY));
    CHECK(f.device.startAdopt(f.candidate, 0, 1000, f.token).is(Err::CONFIG_DIRTY));
    CHECK(f.device.resetUnverified().is(f.count == 5 ? Err::UNSUPPORTED : Err::CONFIG_DIRTY));
    f.trace(0);
    const auto retained = f.device.getSettingsSnapshot();
    CHECK(retained.dirtyReason == dirty.dirtyReason && retained.affectedFields == dirty.affectedFields);
    CHECK(f.device.recover().ok());
    CHECK(f.device.invalidateDeviceState().ok());
    CHECK(f.device.adopt(f.candidate).ok());
  }
}

void pendingReset(Model model) {
  Fixture f(model);
  if (f.count == 5) return;
  CHECK(f.device.adopt(f.candidate).ok());
  f.bus.script.resize(2);
  f.bus.script.back().status = Status::Error(Err::I2C_NACK_DATA, "ambiguous addressed reset");
  CHECK(f.device.reset().is(Err::I2C_NACK_DATA));
  f.bus.trace.clear();
  f.manualClock = true;
  f.start();
  ++f.tick;
  CHECK(f.device.poll(0, 255).inProgress());
  f.trace(0);  // Two ticks since the possible reset. Wait for the rounded third tick.
  CHECK(f.device.getOperationSnapshot().nextPollAtMs == f.tick + 1);
  ++f.tick;
  CHECK(f.device.poll(0, 255).inProgress());
  f.trace(1);
  f.tick += 4;
  CHECK(f.device.poll(0, 255).ok());
  f.take(Err::OK);
  f.trace(f.count);
}

}  // namespace

int main() {
  for (auto model : {Model::TMP116, Model::TMP116N, Model::TMP117, Model::TMP117M, Model::TMP117N, Model::TMP119}) {
    match(model);
    failures(model);
    admission(model);
    crossedLiveLimits(model);
    guards(model);
    cooperativeMatch(model);
    interruptedJobs(model);
    failedJobs(model);
    changedRevision(model);
    unresolvedWrite(model);
    pendingReset(model);
  }
}
