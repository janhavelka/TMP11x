#include "TMP11x/TMP11x.h"
#include "support/FakeTmp11xDevice.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {

using namespace ::TMP11x;
using namespace ::TMP11x::test;

#define CHECK(condition) do { if (!(condition)) { \
  std::fprintf(stderr, "%s:%d: %s\n", __func__, __LINE__, #condition); \
  std::exit(EXIT_FAILURE); \
} } while (false)

constexpr std::uint8_t sequence[] = {0x0F, 0x04, 0x01, 0x02, 0x03, 0x05, 0x06, 0x07, 0x08};
constexpr auto witnessed = ReloadEvidence::SAME_TARGET_UNCHANGED;

struct Fixture {
  ::TMP11x::TMP11x device;
  FakeTmp11xDevice chip;
  FakeTmp11xBus bus;
  Config binding;
  SensorSettings desired;
  RegisterSnapshot scan;
  bool hasOffset;
  std::uint32_t tick = 0;
  std::size_t expireAt = 0;

  explicit Fixture(Model model) : chip(model), hasOffset(model != Model::TMP116 && model != Model::TMP116N) {
    binding.model = model;
    binding.i2cAddress = 0x49;
    binding.i2cUser = &bus;
    binding.i2cWrite = FakeTmp11xBus::write;
    binding.i2cWriteRead = FakeTmp11xBus::writeRead;
    binding.i2cGeneralCall = FakeTmp11xBus::generalCall;
    binding.timeUser = this;
    binding.nowMs = [](void* user) {
      auto& f = *static_cast<Fixture*>(user);
      if (f.expireAt && f.bus.trace.size() == f.expireAt) f.tick = 1000;
      return f.tick++;
    };
    desired.mode = Mode::SHUTDOWN;
    desired.limits = {-256, 384};
    chip.words[15] = hasOffset ? 0x3117 : 0x1116;
    chip.words[1] = 0xE620;  // Shutdown, HIGH, LOW and READY.
    chip.words[2] = 0x0180;
    chip.words[3] = 0xFF00;
    chip.words[4] = 0x3FFF;
    chip.words[5] = 0xCAFE;
    chip.words[6] = 0;
    chip.words[7] = 0xFFFE;
    chip.words[8] = 0x1234;
    CHECK(bus.attach(0x49, chip));
    CHECK(device.bind(binding).ok());
  }

  Status capture() { return device.readPowerOnImage(witnessed, scan); }

  void trace(std::size_t length) const {
    CHECK(bus.trace.size() == length);
    for (std::size_t i = 0; i < length; ++i) {
      const auto& frame = bus.trace[i];
      CHECK(frame.combinedRead && frame.address == 0x49 && frame.rxLen == 2);
      CHECK(frame.tx.size() == 1 && frame.tx[0] == sequence[i]);
      CHECK(frame.timeoutMs && frame.timeoutMs <= 50);
    }
  }

  void compare(std::uint8_t fields, std::uint8_t expected, Err code = Err::OK) const {
    const auto calls = bus.trace.size();
    const auto before = tick;
    std::uint8_t matches = 0xFF;
    const auto status = device.comparePowerOnDefaults(desired, fields, matches);
    if (!status.is(code)) {
      std::fprintf(stderr, "ID %04X, %zu callbacks, expected %s, got %s\n",
                   unsigned(device.identityInfo().raw), calls, errorName(code), errorName(status.code));
    }
    CHECK(status.is(code));
    CHECK(matches == expected && calls == bus.trace.size() && before == tick);
  }

  void unavailable() const { compare(7, 0, Err::RESULT_NOT_AVAILABLE); }
};

void capturedWords(Model model) {
  Fixture f(model);
  f.unavailable();
  f.tick = UINT32_MAX - 3;
  CHECK(f.capture().ok());
  f.trace(9);
  CHECK(f.scan.wordCount == 9 && !f.scan.failedPointer && !f.scan.possibleReadClearMask);
  CHECK(f.scan.identity.model == model && f.scan.identity.compatible);
  const auto& words = f.scan.words;
  CHECK(words[0].observedAtMs && words[1].observedAtMs);
  CHECK(*words[1].observedAtMs - *words[0].observedAtMs >= 5);  // Four ticks before dispatch, then completion.
  CHECK(!words[0].startupReady && words[1].startupReady);
  CHECK(words[2].raw == 0xE620 && words[2].readClearMask == 0xE000 && f.chip.words[1] == 0x0620);
  CHECK(words[5].raw == 0xCAFE && !words[6].raw && words[7].raw == 0xFFFE && words[8].raw == 0x1234);
  CHECK(!std::strcmp(words[7].name(), f.hasOffset ? "OFFSET" : "EEPROM3"));
  CHECK(!std::strcmp(words[8].name(), f.hasOffset ? "EEPROM3" : "EEPROM4"));
  CHECK(words[7].signedCounts().has_value() == f.hasOffset);
  const auto state = f.device.getSettingsSnapshot();
  CHECK(state.startupReady && state.trust == ConfigTrust::UNKNOWN && !f.device.isInitialized());
  CHECK(state.offset.has_value() == f.hasOffset && state.desired.mode == Mode::CONTINUOUS);
  const auto alerts = f.device.getAlertStatus();
  CHECK(alerts.pendingHigh && alerts.pendingLow && alerts.lastConfigSource == ConfigReadSource::POWER_ON_IMAGE);
  CHECK(f.device.healthSnapshot().totalSuccess == 9);
  f.scan = {};  // The caller's editable copy cannot influence comparisons.
  f.compare(7, 7);
  f.compare(0, 0, Err::INVALID_PARAM);
  f.compare(0x10, 0, Err::INVALID_PARAM);
  f.compare(8, 0, f.hasOffset ? Err::INVALID_PARAM : Err::UNSUPPORTED);
  ++f.desired.limits.highCounts;
  f.compare(7, 3);
  f.compare(4, 0);
  --f.desired.limits.lowCounts;
  f.compare(7, 1);
  f.desired.pinFunction = PinFunction::DATA_READY;
  f.compare(7, 0);
  f.desired.managedOffsetCounts = -2;
  if (f.hasOffset) {
    f.compare(15, 8);
    f.desired.managedOffsetCounts = 0;
    f.compare(8, 0);
  } else f.compare(8, 0, Err::UNSUPPORTED);

  Fixture therm(model);
  therm.chip.words[1] = 0xAA31;  // MOD1, HIGH, READY and bit 0 lie outside the stored mask.
  therm.desired.alertMode = AlertMode::THERM;
  therm.desired.mode = Mode::CONTINUOUS;
  CHECK(therm.capture().ok());
  CHECK(therm.scan.words[2].readClearMask == 0x2000 && therm.chip.words[1] == 0x8A31);
  therm.compare(1, 1);
  therm.desired.mode = Mode::SHUTDOWN;
  therm.compare(1, 0);
}

void refused(Model model) {
  Fixture f(model);
  CHECK(f.device.readPowerOnImage(ReloadEvidence::UNKNOWN, f.scan).is(Err::INVALID_PARAM));
  CHECK(f.device.readPowerOnImage(static_cast<ReloadEvidence>(99), f.scan).is(Err::INVALID_PARAM));
  OperationToken token;
  CHECK(f.device.startInitialize(0, 100, token).inProgress());
  CHECK(f.capture().is(Err::BUSY));
  CHECK(f.device.cancel().is(Err::CANCELLED));
  CHECK(f.capture().is(Err::BUSY));
  OperationResult result;
  CHECK(f.device.takeResult(token, result).ok());
  CHECK(f.device.unbind().ok());
  CHECK(f.capture().is(Err::NOT_BOUND));
  f.binding.nowMs = nullptr;
  CHECK(f.device.bind(f.binding).ok());
  CHECK(f.capture().is(Err::CLOCK_REQUIRED));
  f.trace(0);

  Fixture mismatch(model);
  mismatch.chip.words[15] = mismatch.hasOffset ? 0x1116 : 0x1117;
  CHECK(mismatch.capture().is(Err::IDENTITY_MISMATCH));
  mismatch.trace(1);
  CHECK(mismatch.scan.wordCount == 1 && mismatch.scan.failedPointer == 15);
  CHECK(mismatch.scan.identity.rawValid && !mismatch.scan.identity.compatible);
  mismatch.unavailable();

  Fixture early(model);
  early.binding.operationTimeoutMs = 6;
  CHECK(early.device.bind(early.binding).ok());
  CHECK(early.capture().is(Err::OPERATION_TIMEOUT));
  early.trace(1);
  CHECK(!early.device.getSettingsSnapshot().startupReady && early.scan.failedPointer == 4);
  early.unavailable();
}

void unsafeImage(Model model) {
  for (const auto raw : {0x4000, 0x8000, 0xC000}) {
    Fixture f(model);
    f.chip.words[4] = static_cast<std::uint16_t>(raw);
    const bool unlocked = (raw & 0x8000) != 0;
    CHECK(f.capture().is(unlocked ? Err::EEPROM_UNSAFE : Err::MEASUREMENT_NOT_READY));
    CHECK(f.scan.failedPointer == 4 && f.scan.wordCount == 2 && f.scan.words[1].raw == raw);
    CHECK(f.device.getSettingsSnapshot().eepromUnsafe == unlocked);
    if (unlocked) {
      f.chip.words[4] = 0;
      CHECK(f.capture().is(Err::EEPROM_UNSAFE));
      CHECK(f.device.recover().is(Err::EEPROM_UNSAFE));
    }
    f.trace(2);
    f.unavailable();
  }
  Fixture busy(model);
  busy.chip.words[1] |= 0x1000;
  CHECK(busy.capture().is(Err::MEASUREMENT_NOT_READY));
  busy.trace(3);
  CHECK(busy.scan.failedPointer == 1 && busy.scan.words[2].raw == 0xF620);
  CHECK(busy.chip.words[1] == 0x1620 && busy.device.getAlertStatus().pendingHigh);
  busy.unavailable();

  Fixture late(model);
  late.chip.words[4] = 0x8000;
  late.expireAt = 2;
  CHECK(late.capture().is(Err::OPERATION_TIMEOUT));
  CHECK(late.device.getSettingsSnapshot().eepromUnsafe);
  late.trace(2);
  late.unavailable();
}

void interrupted(Model model) {
  for (std::size_t i = 0; i < 9; ++i) {
    Fixture f(model);
    f.bus.script.resize(i + 1);
    f.bus.script.back().receivedBytes = 1;
    f.bus.script.back().consumeOnFailure = true;
    CHECK(f.capture().is(Err::I2C_SHORT_TRANSFER));
    f.trace(i + 1);
    CHECK(f.scan.wordCount == i && f.scan.failedPointer == sequence[i]);
    CHECK(f.scan.possibleReadClearMask == (i == 2 ? 0xE000 : 0));
    CHECK(f.device.getAlertStatus().possibleLoss == (i == 2));
    CHECK(f.device.getAlertStatus().pendingHigh == (i > 2));
    CHECK(f.device.healthSnapshot().totalFailures == 1);
    f.unavailable();

    Fixture late(model);
    late.expireAt = i + 1;
    CHECK(late.capture().is(Err::OPERATION_TIMEOUT));
    late.trace(i + 1);
    CHECK(late.scan.wordCount == i + 1 && late.scan.failedPointer == sequence[i]);
    CHECK(late.device.getAlertStatus().pendingHigh == (i >= 2));
    CHECK(late.device.healthSnapshot().totalSuccess == i + 1);
    late.unavailable();
  }
}

void resetPreflight(Model model) {
  if (model == Model::TMP116 || model == Model::TMP116N) return;
  Fixture pending(model);
  CHECK(pending.capture().ok());
  CHECK(pending.device.resetUnverified().ok());
  pending.unavailable();
  const auto commandTick = pending.tick - 1;
  pending.bus.trace.clear();
  // The owner witnesses a separate power cycle. Soft_Reset alone cannot establish reload.
  CHECK(pending.device.invalidateDeviceState().ok());
  pending.chip.loadProgrammedStartup(pending.chip.words);
  CHECK(pending.capture().ok());
  pending.trace(9);
  const auto& words = pending.scan.words;
  CHECK(words[0].observedAtMs && words[1].observedAtMs);
  CHECK(*words[0].observedAtMs - commandTick >= 4);
  CHECK(*words[1].observedAtMs - *words[0].observedAtMs >= 5);

  for (const bool changed : {false, true}) {
    for (const bool late : {false, true}) {
      Fixture f(model);
      CHECK(f.capture().ok());
      f.bus.trace.clear();
      f.tick = 0;
      if (changed) f.chip.words[15] = 0x1117;
      if (late) f.expireAt = 1;
      else {
        f.bus.script.resize(2);
        f.bus.script.back().status = Status::Error(Err::I2C_BUS, "guard failed");
      }
      // Even a compatible revision change contradicts the selected target.
      // A timely changed ID stops before the scripted guard failure.
      const auto expected = late ? Err::OPERATION_TIMEOUT : changed ? Err::INVALID_CONFIG : Err::I2C_BUS;
      CHECK(f.device.resetUnverified().is(expected));
      f.trace(late || changed ? 1 : 2);
      if (changed) {
        CHECK(f.device.identityInfo().raw == 0x1117 && f.device.identityInfo().compatible);
        CHECK(!f.device.getSettingsSnapshot().startupReady);
      }
      if (changed) f.unavailable();
      else f.compare(7, 7);
    }
  }
}

void continuity(Model model) {
  Fixture f(model);
  CHECK(f.capture().ok());
  if (f.hasOffset) {
    Fixture replaced(model);
    CHECK(replaced.capture().ok());
    replaced.bus.trace.clear();
    replaced.chip.words[15] = 0x1117;  // Compatible family, different revision.
    replaced.chip.words[1] = 0xE620;
    CHECK(replaced.capture().is(Err::INVALID_CONFIG));
    replaced.trace(1);
    CHECK(replaced.scan.failedPointer == 15 && replaced.scan.wordCount == 1);
    CHECK(replaced.scan.identity.compatible && replaced.scan.identity.raw == 0x1117);
    CHECK(!replaced.device.getSettingsSnapshot().startupReady && replaced.chip.words[1] == 0xE620);
    replaced.unavailable();
  }
  RegisterSnapshot dump;
  CHECK(f.device.readRegisterSnapshot(dump).ok());
  f.compare(7, 7);
  CHECK(f.device.adopt(f.desired).ok());
  CHECK(f.capture().is(Err::INVALID_CONFIG));
  f.compare(7, 7);
  CHECK(f.device.setMode(Mode::CONTINUOUS).ok());
  f.unavailable();

  Fixture job(model);
  CHECK(job.capture().ok());
  OperationToken token;
  CHECK(job.device.startInitialize(0, 1000, token).inProgress());
  job.compare(7, 0, Err::BUSY);
  for (unsigned i = 0; i < 32 && job.bus.trace.back().combinedRead; ++i) {
    CHECK(job.device.poll(0, 1).inProgress());
  }
  CHECK(!job.bus.trace.back().combinedRead && job.bus.trace.back().tx[0] == 1);
  CHECK(job.device.cancel().is(Err::CANCELLED));
  job.compare(7, 0, Err::BUSY);
  OperationResult result;
  CHECK(job.device.takeResult(token, result).ok() && result.writePossible);
  job.unavailable();

  for (auto error : {Err::I2C_NOT_STARTED, Err::I2C_BUS}) {
    Fixture attempt(model);
    CHECK(attempt.capture().ok());
    CHECK(attempt.device.adopt(attempt.desired).ok());
    attempt.bus.script.resize(2);  // Guard, then trigger.
    attempt.bus.script.back().status = Status::Error(error, "scripted write outcome");
    TriggerResult result;
    CHECK(attempt.device.triggerOneShot(result).is(error));
    if (error == Err::I2C_NOT_STARTED) attempt.compare(7, 7);
    else attempt.unavailable();
  }

  for (auto pointer : {1, 2, 3, 4, 5, 6, 7, 8, 15}) {
    Fixture changed(model);
    CHECK(changed.capture().ok());
    changed.chip.words[pointer] ^= pointer == 4 ? 0x4000 : pointer == 15 ? 0x1000 : 0x0004;
    RegisterObservation observation;
    const auto status = changed.device.readRegister(static_cast<std::uint8_t>(pointer), observation);
    CHECK(status.is(pointer == 15 && !changed.hasOffset ? Err::IDENTITY_MISMATCH : Err::OK));
    changed.unavailable();
  }

  Fixture failed(model);
  CHECK(failed.capture().ok());
  failed.bus.script.resize(9);
  failed.bus.script.back().status = Status::Error(Err::I2C_TIMEOUT, "lost last word");
  CHECK(failed.capture().is(Err::I2C_TIMEOUT));
  failed.unavailable();

  Fixture lost(model);
  CHECK(lost.capture().ok());
  CHECK(lost.device.invalidateDeviceState().ok());
  lost.unavailable();
  CHECK(lost.capture().ok());
  CHECK(lost.device.bind(lost.binding).ok());
  lost.unavailable();
  CHECK(lost.capture().ok());
  lost.bus.allowGeneralCall = true;
  ::TMP11x::TMP11x* segment[] = {&lost.device};
  CHECK(generalCallReset(lost.binding, segment, 1).status.ok());
  lost.unavailable();
}

}  // namespace

int main() {
  for (auto model : {Model::TMP116, Model::TMP116N, Model::TMP117, Model::TMP117M, Model::TMP117N, Model::TMP119}) {
    capturedWords(model);
    refused(model);
    unsafeImage(model);
    interrupted(model);
    continuity(model);
    resetPreflight(model);
  }
}
