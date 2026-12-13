#include "TMP11x/TMP11x.h"
#include "support/FakeTmp11xDevice.h"

#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {

using namespace ::TMP11x;
using namespace ::TMP11x::test;

#define CHECK(condition) do { if (!(condition)) { \
  std::fprintf(stderr, "%s:%d: %s\n", __func__, __LINE__, #condition); \
  std::exit(EXIT_FAILURE); \
} } while (false)

struct Fixture {
  ::TMP11x::TMP11x sensor;
  FakeTmp11xDevice chip;
  FakeTmp11xBus bus;
  Config config;
  TriggerResult result;
  std::uint32_t tick = 0;
  unsigned pinReads = 0;
  std::size_t expireAt = 0;

  explicit Fixture(Model model) : chip(model) {
    config.model = model;
    config.i2cAddress = 0x49;
    config.settings.mode = Mode::SHUTDOWN;
    config.i2cUser = &bus;
    config.i2cWrite = FakeTmp11xBus::write;
    config.i2cWriteRead = FakeTmp11xBus::writeRead;
    config.timeUser = this;
    config.nowMs = [](void* user) {
      auto& f = *static_cast<Fixture*>(user);
      if (f.expireAt && f.bus.trace.size() == f.expireAt) f.tick += f.config.operationTimeoutMs;
      return f.tick++;
    };
    config.gpioUser = this;
    config.readAlertPin = [](bool& high, void* user) {
      ++static_cast<Fixture*>(user)->pinReads;
      high = false;  // Shared line held low independently of this sensor.
      return Status::Ok();
    };
    chip.words[15] = model == Model::TMP116 || model == Model::TMP116N ? 0x1116 : 0x3117;
    chip.words[2] = 0x6000;
    chip.words[3] = 0x8000;
    chip.applyConfigWord(0x2620);  // Prelatched READY before adoption.
    CHECK(bus.attach(0x49, chip));
  }

  void adopt() {
    CHECK(sensor.bind(config).ok());
    AdoptionEvidence observed;
    CHECK(sensor.adopt(config.settings, observed).ok());
    CHECK(observed.observedFlags == 0x2000 && chip.words[1] == 0x0620);
    bus.trace.clear();
  }

  void trace(std::size_t calls) const {
    CHECK(bus.trace.size() == calls);
    if (!calls) return;
    const auto& guard = bus.trace[0];
    CHECK(guard.address == 0x49 && guard.combinedRead && guard.rxLen == 2);
    CHECK(guard.tx.size() == 1 && guard.tx[0] == 4);
    if (calls == 1) return;
    const auto& write = bus.trace[1];
    CHECK(write.address == 0x49 && !write.combinedRead && !write.rxLen);
    CHECK(write.tx.size() == 3 && write.tx[0] == 1 && write.tx[1] == 0x0E && write.tx[2] == 0x20);
  }

  void issue() {
    bus.trace.clear();
    const auto before = sensor.healthSnapshot();
    CHECK(sensor.triggerOneShot(result).ok());
    trace(2);
    CHECK(result.acknowledged && result.completedAtMs == tick - 1);
    CHECK(result.profileGeneration == sensor.getSettingsSnapshot().verifiedGeneration);
    CHECK(sensor.desiredSettings().mode == Mode::SHUTDOWN);
    CHECK(sensor.healthSnapshot().totalSuccess == before.totalSuccess + 2);
  }

  void observe(bool ready, bool attributable) {
    ConfigurationObservation word;
    CHECK(sensor.readConfiguration(word).ok());
    CHECK(word.dataReady == ready && word.triggerReady == attributable);
  }
};

void attribution(Model model) {
  Fixture f(model);
  f.adopt();
  Sample sample;
  CHECK(f.sensor.readLatest(sample).ok() && !sample.freshConversion);
  f.chip.reportShutdownForOneShot = true;
  f.issue();
  CHECK(f.result.profileGeneration == 1 && !f.pinReads);
  CHECK(f.chip.words[1] == 0x0620);  // MOD=01 during conversion.
  f.tick += 5000;
  bool high = true;
  CHECK(f.sensor.readAlertPinLevel(high).ok() && !high && f.pinReads == 1);
  f.observe(false, false);
  for (int i = 0; i < 8; ++i) CHECK(f.chip.addOneShotConversion(3200));
  f.observe(true, true);
  f.observe(false, false);
  CHECK(f.sensor.getLastSample(sample).ok() && !sample.freshConversion && sample.raw == 0);
  f.chip.reportShutdownForOneShot = false;
  f.issue();
  f.chip.words[1] = 0x2E20;  // The other permitted MOD readback.
  RegisterObservation word;
  CHECK(f.sensor.readRegister(1, word).ok());
  const auto snapshot = f.sensor.getSettingsSnapshot();
  CHECK(snapshot.config && snapshot.config->triggerReady);
  CHECK(f.sensor.readLatest(sample).ok() && sample.raw == 3200 && !sample.freshConversion);
}

void retriggers(Model model) {
  for (bool prelatched : {false, true}) {
    Fixture f(model);
    f.adopt();
    f.issue();
    if (prelatched) f.chip.words[1] |= 0x2000;
    f.issue();
    if (!prelatched) f.chip.words[1] |= 0x2000;  // Late previous shot is indistinguishable.
    f.observe(true, false);
    f.issue();
    f.chip.words[1] |= 0x2000;
    f.observe(true, false);
    CHECK(f.sensor.recover().ok());
    f.issue();
    CHECK(f.result.profileGeneration == 2);
    f.chip.words[1] |= 0x2000;
    f.observe(true, true);
  }
}

void lostAttribution(Model model) {
  for (auto bit : {0x0004, 0x0008}) {
    Fixture f(model);
    f.adopt();
    f.issue();
    bool high = true;
    CHECK(f.sensor.readAlertPinLevel(high).ok() && !high);
    f.chip.words[1] = static_cast<std::uint16_t>(0x2E20 | bit);
    f.observe(true, false);
    CHECK(f.sensor.configTrust() == ConfigTrust::DIRTY);
    f.bus.trace.clear();
    CHECK(f.sensor.triggerOneShot(f.result).is(Err::CONFIG_DIRTY));
    f.trace(0);
  }
  for (auto pointer : {0, 1}) {
    Fixture f(model);
    f.adopt();
    f.issue();
    f.chip.words[1] |= 0x2000;
    RegisterObservation word;
    if (pointer == 1) f.bus.script.push_back({Status::Error(Err::I2C_BUS, "lost CONFIG"), 0, true});
    CHECK(f.sensor.readRegister(pointer, word).is(pointer ? Err::I2C_BUS : Err::OK));
    f.chip.words[1] |= 0x2000;
    f.observe(true, false);
  }
}

void failures(Model model) {
  Fixture f(model);
  CHECK(f.sensor.triggerOneShot(f.result).is(Err::NOT_BOUND));
  CHECK(f.sensor.bind(f.config).ok());
  CHECK(f.sensor.triggerOneShot(f.result).is(Err::NOT_INITIALIZED));
  f.trace(0);
  f.adopt();
  f.bus.script.push_back({Status::Error(Err::I2C_BUS, "failed guard")});
  CHECK(f.sensor.triggerOneShot(f.result).is(Err::I2C_BUS));
  CHECK(!f.result.completedAtMs && f.sensor.configTrust() == ConfigTrust::VERIFIED);
  f.trace(1);
  f.bus.trace.clear();
  f.chip.words[4] = 0x4000;
  CHECK(f.sensor.triggerOneShot(f.result).is(Err::MEASUREMENT_NOT_READY));
  f.trace(1);
  f.bus.trace.clear();
  f.chip.words[4] = 0x8000;
  CHECK(f.sensor.triggerOneShot(f.result).is(Err::EEPROM_UNSAFE));
  f.chip.words[4] = 0;
  CHECK(f.sensor.triggerOneShot(f.result).is(Err::EEPROM_UNSAFE));
  f.trace(1);
  CHECK(!f.result.acknowledged && !f.result.completedAtMs);

  Fixture refused(model);
  refused.adopt();
  refused.bus.script.resize(2);
  refused.bus.script.back().status = Status::Error(Err::I2C_NOT_STARTED, "route refused");
  CHECK(refused.sensor.triggerOneShot(refused.result).is(Err::I2C_NOT_STARTED));
  refused.trace(2);
  CHECK(!refused.result.acknowledged && !refused.result.completedAtMs && !refused.result.profileGeneration);
  CHECK(refused.sensor.configTrust() == ConfigTrust::VERIFIED);
  refused.issue();

  Fixture ambiguous(model);
  ambiguous.adopt();
  ambiguous.bus.script.resize(2);
  ambiguous.bus.script.back().status = Status::Error(Err::I2C_NACK_DATA, "ambiguous trigger");
  ambiguous.bus.script.back().failedWriteWord = 0x0E20;
  CHECK(ambiguous.sensor.triggerOneShot(ambiguous.result).is(Err::I2C_NACK_DATA));
  ambiguous.trace(2);
  CHECK(!ambiguous.result.acknowledged && ambiguous.result.completedAtMs && ambiguous.result.profileGeneration == 1);
  CHECK(ambiguous.sensor.getSettingsSnapshot().dirtyReason == DirtyReason::AMBIGUOUS_WRITE);
  ambiguous.chip.words[1] |= 0x2000;
  ambiguous.observe(true, false);

  for (auto calls : {1u, 2u}) {
    Fixture late(model);
    late.adopt();
    late.expireAt = calls;
    CHECK(late.sensor.triggerOneShot(late.result).is(Err::OPERATION_TIMEOUT));
    late.trace(calls);
    CHECK(late.result.acknowledged == (calls == 2) && late.result.completedAtMs.has_value() == (calls == 2));
    CHECK(late.sensor.healthSnapshot().totalFailures == 0);
  }
}

void ownership(Model model) {
  Fixture f(model);
  f.adopt();
  for (auto kind : {ReadKind::LATEST, ReadKind::ONE_SHOT}) {
    f.issue();
    f.bus.trace.clear();
    OperationToken token;
    CHECK(f.sensor.startRead(kind, 0, 500, token).inProgress());
    CHECK(f.sensor.triggerOneShot(f.result).is(Err::BUSY) && !f.result.completedAtMs);
    CHECK(f.sensor.cancel().is(Err::CANCELLED));
    CHECK(f.sensor.triggerOneShot(f.result).is(Err::BUSY));
    OperationResult result;
    CHECK(f.sensor.takeResult(token, result).ok());
    f.trace(0);
    f.chip.words[1] |= 0x2000;
    f.observe(true, false);
    CHECK(f.sensor.recover().ok());
  }
  f.issue();
  CHECK(f.sensor.invalidateDeviceState().ok());
  CHECK(f.sensor.triggerOneShot(f.result).is(Err::NOT_INITIALIZED));
  f.chip.words[1] = 0x2620;
  CHECK(f.sensor.adopt(f.config.settings).ok());
  const auto adopted = f.sensor.getSettingsSnapshot();
  CHECK(adopted.config && !adopted.config->triggerReady);
  f.issue();
  OperationToken token;
  CHECK(f.sensor.startRecover(0, 100, token).inProgress());
  CHECK(f.sensor.cancel().is(Err::CANCELLED));
  OperationResult result;
  CHECK(f.sensor.takeResult(token, result).ok());
  f.chip.words[1] |= 0x2000;
  f.observe(true, false);
  CHECK(f.sensor.recover().ok());
  f.issue();
  CHECK(f.sensor.bind(f.config).ok());
  CHECK(f.sensor.triggerOneShot(f.result).is(Err::NOT_INITIALIZED));
  CHECK(f.sensor.begin().ok());
  f.issue();
  if (model != Model::TMP116 && model != Model::TMP116N) {
    f.bus.script.push_back({Status::Error(Err::I2C_BUS, "reset guard failed")});
    CHECK(f.sensor.reset().is(Err::I2C_BUS));
    f.chip.words[1] |= 0x2000;
    f.observe(true, false);
  }
  CHECK(f.sensor.end().ok());
  CHECK(f.sensor.triggerOneShot(f.result).is(Err::NOT_INITIALIZED));
  f.config.settings.mode = Mode::CONTINUOUS;
  CHECK(f.sensor.begin(f.config).ok());
  f.bus.trace.clear();
  CHECK(f.sensor.triggerOneShot(f.result).is(Err::INVALID_CONFIG));
  f.trace(0);
}

void managedBoundary(Model model) {
  Fixture f(model);
  f.adopt();
  f.issue();
  f.chip.words[1] |= 0x2000;
  f.bus.trace.clear();
  OperationToken token;
  CHECK(f.sensor.startRead(ReadKind::ONE_SHOT, 0, 1000, token).inProgress());
  CHECK(f.sensor.poll(0, 5).inProgress());
  CHECK(f.bus.trace.size() == 5);
  CHECK(f.bus.trace[2].tx == std::vector<std::uint8_t>({1, 6, 0x20}));
  CHECK(f.bus.trace[4].tx == std::vector<std::uint8_t>({1, 0x0E, 0x20}));
  for (int i = 0; i < 8; ++i) CHECK(f.chip.addOneShotConversion(3200));
  f.tick += 200;
  CHECK(f.sensor.poll(0, 2).ok());
  OperationResult result;
  CHECK(f.sensor.takeResult(token, result).ok() && result.sample && result.sample->freshConversion);
  f.issue();
  f.chip.words[1] |= 0x2000;
  f.observe(true, true);
}

}  // namespace

int main() {
  for (auto model : {Model::TMP116, Model::TMP116N, Model::TMP117, Model::TMP117M, Model::TMP117N, Model::TMP119}) {
    attribution(model);
    retriggers(model);
    lostAttribution(model);
    failures(model);
    ownership(model);
    managedBoundary(model);
  }
}
