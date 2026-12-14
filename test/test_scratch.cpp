#include "TMP11x/TMP11x.h"
#include "support/FakeTmp11xDevice.h"

#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {

using namespace ::TMP11x;
using namespace ::TMP11x::test;
using Bytes = std::vector<std::uint8_t>;

#define CHECK(condition) do { if (!(condition)) { \
  std::fprintf(stderr, "%s:%d: %s\n", __func__, __LINE__, #condition); \
  std::exit(EXIT_FAILURE); \
} } while (false)

struct Fixture {
  FakeTmp11xDevice chip;
  FakeTmp11xBus bus;
  ::TMP11x::TMP11x device;
  Config config;
  ScratchResult result;
  const bool four;
  const Bytes pointers;
  std::uint32_t tick = 0;
  std::size_t expireAt = 0;

  explicit Fixture(Model model) : chip(model), four(model == Model::TMP116 || model == Model::TMP116N),
      pointers(four ? Bytes{5, 6, 7, 8} : Bytes{5, 6, 8}) {
    chip.words[15] = four ? 0x1116 : 0x2117;
    chip.generalCallImage = FakeTmp11xDevice::RegisterWords{
        0, 0x0220, 0x1200, 0xFE00, 0, 0x1234, 0, 0xFFFE, 0xABCD};
    chip.powerOn();
    CHECK(bus.attach(0x49, chip));
    config.model = model;
    config.i2cAddress = 0x49;
    config.i2cUser = &bus;
    config.i2cWriteRead = FakeTmp11xBus::writeRead;
    config.i2cWrite = [](std::uint8_t, const std::uint8_t*, std::size_t, std::uint32_t, void*) -> Status {
      std::abort();  // Scratch must never reach the ordinary write callback.
    };
    config.i2cScratchWrite = FakeTmp11xBus::write;
    config.operationTimeoutMs = 30;
    config.timeUser = this;
    config.nowMs = [](void* user) {
      auto& f = *static_cast<Fixture*>(user);
      if (f.expireAt && f.bus.trace.size() == f.expireAt) f.tick = 100;
      return f.tick++;
    };
    CHECK(device.bind(config).ok());
  }

  Status write(std::uint8_t index = 1, TraceabilityLoss consent = TraceabilityLoss::ACKNOWLEDGE) {
    return device.writeEepromScratch(index, 0xA55A, consent, result);
  }

  void noWrite(std::size_t reads) const {
    CHECK(!result.attempted() && !result.transferStatus);
    CHECK(bus.trace.size() == reads);
    for (const auto& frame : bus.trace) CHECK(frame.combinedRead);
  }
};

void mappedScratch(Model model) {
  Fixture f(model);
  const auto cells = f.chip.generalCallImage;
  for (std::size_t i = 0; i < f.pointers.size(); ++i) {
    const auto pointer = f.pointers[i];
    f.bus.trace.clear();
    f.tick = UINT32_MAX - 3;
    f.chip.armScratch(pointer);
    f.chip.words[1] |= 0xE000;
    f.chip.words[4] = 0x3FFF;
    CHECK(f.write(static_cast<std::uint8_t>(i + 1)).ok());
    CHECK(f.result.attempted() && f.result.transferStatus->ok());
    const auto& original = f.result.original;
    CHECK(!original.failedPointer && original.identity.compatible && original.identity.model == model);
    CHECK(original.identity.raw == (f.four ? 0x1116 : 0x2117));
    CHECK(original.wordCount == f.pointers.size() && original.lock && original.lock->raw == 0x3FFF);
    CHECK(original.identityAtMs && original.words[0].observedAtMs);
    CHECK(*original.words[0].observedAtMs - *original.identityAtMs >= 5);
    for (std::size_t j = 0; j < f.pointers.size(); ++j) {
      const auto& word = original.words[j];
      CHECK(word.pointer == f.pointers[j] && word.raw == cells->at(f.pointers[j]));
      CHECK(word.observedAtMs && original.lock->observedAtMs);
      CHECK(*original.lock->observedAtMs - *word.observedAtMs < 10);
    }

    std::vector<Bytes> expected = f.four ? std::vector<Bytes>{{15},{5},{6},{7},{8},{4}}
                                         : std::vector<Bytes>{{15},{5},{6},{8},{4}};
    expected.push_back({pointer, 0xA5, 0x5A});
    CHECK(f.bus.trace.size() == expected.size());
    std::uint32_t previous = 30;
    for (std::size_t j = 0; j < expected.size(); ++j) {
      const auto& frame = f.bus.trace[j];
      CHECK(frame.address == 0x49 && frame.tx == expected[j]);
      CHECK(frame.combinedRead == (j + 1 < expected.size()) && frame.rxLen == (frame.combinedRead ? 2u : 0u));
      CHECK(frame.timeoutMs && frame.timeoutMs < previous);
      previous = frame.timeoutMs;
    }
    CHECK(f.chip.words[1] == 0xE220 && f.chip.words[pointer] == 0xA55A && f.chip.generalCallImage == cells);
    CHECK(f.chip.cycles[pointer] == 0 && !f.device.isInitialized());
    if (!f.four) CHECK(f.chip.words[7] == 0xFFFE);
    f.chip.powerOn();
    CHECK(f.chip.words[pointer] == cells->at(pointer));
    CHECK(f.device.invalidateDeviceState().ok());
  }
}

void refusals(Model model) {
  Fixture f(model);
  f.result.transferStatus = Status::Ok();
  CHECK(f.write(1, TraceabilityLoss::REFUSE).is(Err::INVALID_PARAM));
  CHECK(f.write(1, static_cast<TraceabilityLoss>(2)).is(Err::INVALID_PARAM));
  CHECK(f.write(0).is(Err::INVALID_PARAM) && f.write(f.four ? 5 : 4).is(Err::INVALID_PARAM));
  CHECK(!f.tick);
  OperationToken token;
  CHECK(f.device.startInitialize(0, 100, token).inProgress());
  CHECK(f.write().is(Err::BUSY));
  CHECK(f.device.cancel().is(Err::CANCELLED) && f.write().is(Err::BUSY));
  OperationResult result;
  CHECK(f.device.takeResult(token, result).ok());
  f.config.i2cScratchWrite = nullptr;
  CHECK(f.device.configure(f.config).is(Err::INVALID_CONFIG));
  CHECK(f.device.bind(f.config).ok() && f.write().is(Err::UNSUPPORTED));
  f.config.i2cScratchWrite = FakeTmp11xBus::write;
  f.config.nowMs = nullptr;
  CHECK(f.device.bind(f.config).ok() && f.write().is(Err::CLOCK_REQUIRED));
  CHECK(f.device.unbind().ok() && f.write().is(Err::NOT_BOUND));
  f.noWrite(0);

  Fixture mismatch(model);
  mismatch.chip.words[15] = mismatch.four ? 0x2117 : 0x1116;
  CHECK(mismatch.write().is(Err::IDENTITY_MISMATCH));
  CHECK(mismatch.result.original.failedPointer == 15 && mismatch.result.original.identity.rawValid);
  mismatch.noWrite(1);

  Fixture shortWait(model);
  shortWait.config.operationTimeoutMs = 6;  // Two ticks through ID return, four needed for startup.
  CHECK(shortWait.device.bind(shortWait.config).ok() && !shortWait.chip.words[4]);
  CHECK(shortWait.write().is(Err::OPERATION_TIMEOUT));
  CHECK(!shortWait.device.getSettingsSnapshot().startupReady && !shortWait.result.original.wordCount);
  shortWait.noWrite(1);

  if (!f.four) {
    Fixture replaced(model);
    RegisterSnapshot image;
    CHECK(replaced.device.readPowerOnImage(ReloadEvidence::SAME_TARGET_UNCHANGED, image).ok());
    replaced.bus.trace.clear();
    replaced.chip.words[15] = 0x3117;
    CHECK(replaced.write().is(Err::INVALID_CONFIG));
    CHECK(!replaced.device.getSettingsSnapshot().startupReady);
    replaced.noWrite(1);
  }
}

void replacementBeforeScratch(Model model) {
  for (const bool late : {false, true}) {
    Fixture f(model);
    RegisterSnapshot image;
    CHECK(f.device.readPowerOnImage(ReloadEvidence::SAME_TARGET_UNCHANGED, image).ok());
    f.chip.words[5] ^= 1;
    f.bus.trace.clear();
    f.chip.armScratch(5);
    if (late) f.expireAt = 2;
    CHECK(f.write().is(late ? Err::OPERATION_TIMEOUT : Err::INVALID_CONFIG));
    CHECK(!f.device.getSettingsSnapshot().startupReady);
    CHECK(f.result.original.failedPointer == 5 && f.result.original.wordCount == 1);
    CHECK(f.result.original.words[0].raw == f.chip.words[5]);
    f.noWrite(2);
  }
  if (model == Model::TMP116 || model == Model::TMP116N) return;
  for (const bool diagnostic : {true, false}) {
    Fixture f(model);
    RegisterSnapshot image;
    CHECK(f.device.readPowerOnImage(ReloadEvidence::SAME_TARGET_UNCHANGED, image).ok());
    f.chip.words[15] = 0x3117;
    f.bus.trace.clear();
    if (diagnostic) CHECK(f.device.probe().ok());
    else {
      f.expireAt = 1;
      CHECK(f.device.readPowerOnImage(ReloadEvidence::SAME_TARGET_UNCHANGED, image).is(Err::OPERATION_TIMEOUT));
      f.expireAt = 0;
    }
    CHECK(!f.device.getSettingsSnapshot().startupReady);
    f.chip.armScratch(5);
    CHECK(f.write().ok());
    const auto& original = f.result.original;
    CHECK(original.identity.raw == 0x3117 && original.identityAtMs && original.words[0].observedAtMs);
    CHECK(*original.words[0].observedAtMs - *original.identityAtMs >= 5);
  }
}

void readFaults(Model model) {
  const Bytes reads = model == Model::TMP116 || model == Model::TMP116N
      ? Bytes{15, 5, 6, 7, 8, 4} : Bytes{15, 5, 6, 8, 4};
  for (std::size_t i = 0; i < reads.size(); ++i) {
    Fixture partial(model);
    partial.bus.script.resize(i + 1);
    partial.bus.script.back().receivedBytes = 1;
    CHECK(partial.write().is(Err::I2C_SHORT_TRANSFER));
    partial.noWrite(i + 1);
    CHECK(partial.result.original.failedPointer == reads[i]);
    CHECK(partial.result.original.wordCount == (i ? i - 1 : 0));
    CHECK(partial.device.healthSnapshot().totalFailures == 1);

    Fixture late(model);
    late.expireAt = i + 1;
    CHECK(late.write().is(Err::OPERATION_TIMEOUT));
    late.noWrite(i + 1);
    CHECK(late.result.original.failedPointer == reads[i]);
    CHECK(late.result.original.wordCount == (reads[i] == 4 ? i - 1 : i));
    CHECK(late.device.healthSnapshot().totalSuccess == i + 1);
  }
  for (const auto guard : {0x4000, 0x8000, 0xC000}) {
    Fixture f(model);
    f.chip.words[4] = static_cast<std::uint16_t>(guard);
    CHECK(f.write().is(guard == 0x4000 ? Err::MEASUREMENT_NOT_READY : Err::EEPROM_UNSAFE));
    CHECK(f.result.original.lock && f.result.original.lock->raw == guard);
    f.noWrite(reads.size());
    if (guard & 0x8000) {
      f.chip.words[4] = 0;
      CHECK(f.write().is(Err::EEPROM_UNSAFE));
      f.noWrite(reads.size());
    }
  }
  // The guard arrives one tick before expiry. The write needs its own grant.
  Fixture lastTick(model);
  lastTick.config.operationTimeoutMs = lastTick.four ? 16 : 14;
  CHECK(lastTick.device.bind(lastTick.config).ok());
  CHECK(lastTick.write().is(Err::OPERATION_TIMEOUT));
  CHECK(lastTick.result.original.lock && !lastTick.result.original.failedPointer);
  lastTick.noWrite(reads.size());

  Fixture lateLock(model);
  lateLock.chip.words[4] = 0x8000;
  lateLock.expireAt = reads.size();
  CHECK(lateLock.write().is(Err::OPERATION_TIMEOUT));
  CHECK(lateLock.write().is(Err::EEPROM_UNSAFE));
  lateLock.noWrite(reads.size());
}

void writeOutcomes(Model model) {
  for (const auto code : {Err::OK, Err::I2C_TIMEOUT, Err::I2C_NOT_STARTED}) {
    Fixture f(model);
    RegisterSnapshot image;
    CHECK(f.device.readPowerOnImage(ReloadEvidence::SAME_TARGET_UNCHANGED, image).ok());
    f.bus.trace.clear();
    f.chip.armScratch(5);
    f.bus.script.resize(f.pointers.size() + 3);
    auto& last = f.bus.script.back();
    if (code == Err::OK) f.expireAt = f.bus.script.size();
    else last.status = Status::Error(code, "scripted");
    last.failedWriteWord = 0xA55A;
    CHECK(f.write().is(code == Err::OK ? Err::OPERATION_TIMEOUT : code));
    CHECK(f.result.transferStatus && f.result.transferStatus->is(code));
    const bool attempted = code != Err::I2C_NOT_STARTED;
    CHECK(f.result.attempted() == attempted);
    CHECK(f.result.original.words[0].raw == 0x1234);
    CHECK(f.bus.trace.size() == f.pointers.size() + 3 && !f.bus.trace.back().combinedRead);
    CHECK(f.chip.words[5] == (attempted ? 0xA55A : 0x1234));
    CHECK(!f.chip.cycles[5]);
    const auto health = f.device.healthSnapshot();
    CHECK(health.totalFailures == (code == Err::I2C_TIMEOUT ? 1u : 0u));
    CHECK(health.totalSuccess == 9 + f.pointers.size() + 2 + (code == Err::OK));
    std::uint8_t matches{};
    const auto comparison = f.device.comparePowerOnDefaults(f.config.settings, 1, matches);
    CHECK(comparison.is(attempted ? Err::RESULT_NOT_AVAILABLE : Err::OK));
  }

  Fixture managed(model);
  managed.config.i2cWrite = FakeTmp11xBus::write;
  managed.config.operationTimeoutMs = 1000;  // Full setup includes profile replay and verification.
  CHECK(managed.device.begin(managed.config).ok());
  const auto before = managed.device.getSettingsSnapshot();
  managed.chip.armScratch(managed.four ? 7 : 8);
  managed.bus.script.resize(managed.pointers.size() + 3);
  managed.bus.script.back().status = Status::Error(Err::I2C_TIMEOUT, "lost ACK");
  CHECK(managed.write(3).is(Err::I2C_TIMEOUT));
  const auto after = managed.device.getSettingsSnapshot();
  CHECK(after.trust == ConfigTrust::VERIFIED && after.verifiedGeneration == before.verifiedGeneration);
  CHECK(after.affectedFields == 0 && after.readyPending == before.readyPending);
}

}  // namespace

int main() {
  for (auto model : {Model::TMP116, Model::TMP116N, Model::TMP117, Model::TMP117M, Model::TMP117N, Model::TMP119}) {
    mappedScratch(model);
    refusals(model);
    replacementBeforeScratch(model);
    readFaults(model);
    writeOutcomes(model);
  }
}
