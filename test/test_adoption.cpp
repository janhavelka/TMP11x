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
  std::size_t count;
  std::uint32_t tick = 0;
  std::size_t expireAt = 0;
  bool renew = false;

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
      return f.tick++;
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
  CHECK(f.device.adopt(f.candidate, f.evidence, static_cast<ReloadEvidence>(255)).is(Err::INVALID_PARAM));
  if (f.count == 5) {
    f.candidate.managedOffsetCounts = 0;
    CHECK(f.device.adopt(f.candidate).is(Err::UNSUPPORTED));
    f.candidate.managedOffsetCounts.reset();
  }
  f.candidate.alertMode = AlertMode::THERM;
  f.candidate.limits = {384, -256};
  CHECK(f.device.adopt(f.candidate).is(Err::INVALID_CONFIG));
  f.candidate.alertMode = AlertMode::ALERT;
  f.trace(0);
  f.chip.words[2] = 0xFF00;
  f.chip.words[3] = 0x0180;
  CHECK(f.device.adopt(f.candidate).ok());
  f.trace(f.count);
}

void guards(Model model) {
  Fixture f(model);
  f.chip.words[4] = 0x8000;
  CHECK(f.device.adopt(f.candidate, f.evidence).is(Err::EEPROM_UNSAFE));
  CHECK(f.evidence.failedPointer == 4);
  f.chip.words[4] = 0;
  CHECK(f.device.adopt(f.candidate).is(Err::EEPROM_UNSAFE));
  f.trace(2);
  f.unchanged();

  Fixture busy(model);
  busy.chip.words[1] = 0xBE20;  // BUSY and a mismatching mode. Renew before comparing.
  busy.renew = true;
  CHECK(busy.device.adopt(busy.candidate, busy.evidence).ok());
  constexpr std::uint8_t renewed[] = {15, 4, 1, 4, 1, 2, 3, 7};
  busy.trace(busy.count + 2, renewed);
  CHECK(busy.evidence.observedFlags == 0xA000 && busy.evidence.config && busy.evidence.config->raw == 0x0220);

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

}  // namespace

int main() {
  for (auto model : {Model::TMP116, Model::TMP116N, Model::TMP117, Model::TMP117M, Model::TMP117N, Model::TMP119}) {
    match(model);
    failures(model);
    admission(model);
    guards(model);
  }
}
