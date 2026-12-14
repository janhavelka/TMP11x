#include "Programming.h"
#include "support/FakeTmp11xDevice.h"

#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {

using namespace ::TMP11x;
using namespace ::TMP11x::test;
using detail::ProgramRequest;
using detail::ProgramSteps;
using Device = ::TMP11x::TMP11x;
using Frames = std::vector<std::vector<std::uint8_t>>;

#define CHECK(condition) do { if (!(condition)) { \
  std::fprintf(stderr, "%s:%d: %s\n", __func__, __LINE__, #condition); \
  std::exit(EXIT_FAILURE); \
} } while (false)

struct Fixture {
  FakeTmp11xDevice chip;
  FakeTmp11xBus bus;
  Device device;
  Config config;
  OperationToken token;
  const bool four;
  std::uint32_t tick = 0;
  bool automatic = true;
  std::size_t expireAt = 0;

  explicit Fixture(Model model) : chip(model), four(model == Model::TMP116 || model == Model::TMP116N) {
    chip.words[15] = four ? 0x1116 : 0x2117;
    chip.generalCallImage = FakeTmp11xDevice::RegisterWords{
        0, 0x0620, 0x1200, 0xFE00, 0, 0x1234, 0, 0xFFFE, 0xABCD};
    chip.powerOn();
    CHECK(bus.attach(0x49, chip));
    config.model = model;
    config.i2cAddress = 0x49;
    config.i2cUser = &bus;
    config.i2cWriteRead = FakeTmp11xBus::writeRead;
    config.i2cWrite = FakeTmp11xBus::write;
    config.i2cScratchWrite = FakeTmp11xBus::write;
    config.timeUser = this;
    config.nowMs = [](void* user) {
      auto& f = *static_cast<Fixture*>(user);
      if (f.expireAt && f.bus.trace.size() == f.expireAt) f.tick += 1000;
      return f.automatic ? f.tick++ : f.tick;
    };
    CHECK(device.bind(config).ok());
  }

  void image() {
    RegisterSnapshot scan;
    CHECK(device.readPowerOnImage(ReloadEvidence::SAME_TARGET_UNCHANGED, scan).ok());
    bus.trace.clear();
  }

  void start(const ProgramRequest& request, std::uint16_t locations, std::uint32_t timeout = 100) {
    if (locations) chip.armSession(locations);
    automatic = false;
    CHECK(ProgramSteps::admitPreflight(device, request, timeout, token).inProgress());
    CHECK(device.getOperationSnapshot().kind == OperationKind::PROGRAM);
    CHECK(device.poll(0, 0).inProgress() && bus.trace.empty());
    OperationToken second;
    CHECK(ProgramSteps::admitPreflight(device, request, timeout, second).is(Err::BUSY));
    CHECK(!second.issuer && device.invalidateDeviceState().is(Err::BUSY));
  }

  Status step(std::uint8_t allowance = 1) {
    const auto at = device.getOperationSnapshot().nextPollAtMs;
    if (at) tick = *at;
    const auto before = bus.trace.size();
    const auto status = device.poll(0, allowance);
    CHECK(bus.trace.size() <= before + allowance);
    return status;
  }

  OperationResult finish(Err expected, std::uint8_t allowance = 1) {
    for (unsigned n = 0; n < 300 && !device.resultPending(); ++n) step(allowance);
    CHECK(device.resultPending());
    if (!device.poll(0, 1).is(expected)) {
      std::fprintf(stderr, "expected %s, got %s after %zu frames\n", errorName(expected),
                   errorName(device.poll(0, 1).code), bus.trace.size());
      CHECK(false);
    }
    OperationResult result;
    CHECK(device.takeResult({}, result).is(Err::TOKEN_MISMATCH));
    CHECK(device.takeResult(token, result).ok());
    CHECK(result.kind == OperationKind::PROGRAM && result.program && result.status.is(expected));
    CHECK(result.callbackCount == bus.trace.size());
    CHECK(!device.resultPending());
    for (const auto& frame : bus.trace) {
      CHECK(frame.combinedRead || (frame.tx.size() == 3 && frame.tx[0] == 1 && frame.tx[1] == 6 && frame.tx[2] == 0x20));
    }
    for (auto cycles : chip.cycles) CHECK(!cycles);
    return result;
  }

  void trace(const Frames& expected) const {
    CHECK(expected.size() == bus.trace.size());
    for (std::size_t i = 0; i < expected.size(); ++i) {
      const auto& frame = bus.trace[i];
      CHECK(frame.tx == expected[i] && frame.address == 0x49 && frame.timeoutMs && frame.timeoutMs <= 50);
      CHECK(frame.combinedRead == (expected[i].size() == 1));
      CHECK(frame.rxLen == (frame.combinedRead ? 2u : 0u));
    }
  }

  ProgramRequest full() const {
    ProgramRequest request;
    request.settings.mode = Mode::SHUTDOWN;
    request.settings.limits = {-512, 4608};
    request.fields = four ? 7 : 15;
    if (!four) request.settings.managedOffsetCounts = -2;
    request.data = {0x1234, 0, four ? 0xFFFE : 0xABCD, std::nullopt};
    if (four) request.data[3] = 0xABCD;
    request.consent = TraceabilityLoss::ACKNOWLEDGE;
    return request;
  }
};

ProgramRequest highOnly() {
  ProgramRequest request;
  request.fields = 4;
  request.settings.limits.highCounts = 0x1200;
  return request;
}

void plans(Model model) {
  for (const bool image : {false, true}) {
    for (const bool change : {false, true}) {
      Fixture f(model);
      if (image) f.image();
      auto request = f.full();
      if (change) {
        request.settings.limits.lowCounts = -1;
        request.data[1] = 0xA55A;
      }
      const auto cells = f.chip.generalCallImage;
      const bool allMatch = image && !change;
      f.start(request, image ? (change ? 0x48 : 0) : 0x01EE);
      request = {};  // Admission owns a complete copy.
      const auto result = f.finish(Err::OK, 32);
      const auto& plan = *result.program;
      CHECK(plan.selected == 0x01EE && plan.skipped == (image ? (change ? 0x01A6 : 0x01EE) : 0));
      CHECK(plan.words[1] == 0x0620 && plan.words[2] == 0x1200 && plan.words[3] == (change ? 0xFFFF : 0xFE00));
      CHECK(plan.words[5] == 0x1234 && plan.words[6] == (change ? 0xA55A : 0));
      CHECK(plan.words[7] == 0xFFFE && plan.words[8] == 0xABCD);
      const auto& original = plan.original;
      CHECK(original.identity.compatible && original.lock && !original.lock->raw && !original.failedPointer);
      CHECK(original.wordCount == (f.four ? 4 : 3));
      Frames frames = f.four ? Frames{{15}, {5}, {6}, {7}, {8}, {4}} : Frames{{15}, {5}, {6}, {8}, {4}};
      for (std::size_t i = 0; i < original.wordCount; ++i) {
        CHECK(original.words[i].pointer == frames[i + 1][0]);
        CHECK(original.words[i].raw == cells->at(frames[i + 1][0]));
      }
      CHECK(result.writePossible == !allMatch);
      if (!allMatch) frames.insert(frames.end(), {{1, 6, 0x20}, {1}, {4}});
      f.trace(frames);
      CHECK(f.chip.generalCallImage == cells && f.chip.words[4] == 0);
      CHECK(f.device.configTrust() == (allMatch ? ConfigTrust::UNKNOWN : ConfigTrust::DIRTY));
    }
  }

  Fixture f(model);
  ProgramRequest data;
  data.data[2] = 0;
  data.consent = TraceabilityLoss::ACKNOWLEDGE;
  const auto expected = f.four ? 0x80 : 0x100;
  f.start(data, expected);
  const auto result = f.finish(Err::OK);
  CHECK(result.program->selected == expected && !result.program->skipped);
  CHECK(f.chip.words[7] == 0xFFFE);
}

void admission(Model model) {
  Fixture f(model);
  OperationToken token{&f.device, 23};
  const auto reject = [&](const ProgramRequest& request, Err error) {
    CHECK(ProgramSteps::admitPreflight(f.device, request, 100, token).is(error));
    CHECK(token.serial == 23 && !f.device.operationActive() && !f.device.resultPending());
    CHECK(f.bus.trace.empty() && !f.tick);
  };
  reject({}, Err::INVALID_PARAM);
  auto request = highOnly();
  request.fields = 16;
  reject(request, Err::INVALID_PARAM);
  request.fields = 1;  // Continuous start is unsupported even on a qualified image.
  reject(request, Err::UNSUPPORTED);
  request.fields = 8;
  reject(request, f.four ? Err::UNSUPPORTED : Err::INVALID_PARAM);
  request = {};
  request.data[0] = 0;
  reject(request, Err::INVALID_PARAM);
  request.consent = static_cast<TraceabilityLoss>(2);
  reject(request, Err::INVALID_PARAM);
  if (!f.four) {
    request = f.full();
    request.data[3] = 0;
    reject(request, Err::INVALID_PARAM);
  }
  CHECK(ProgramSteps::admitPreflight(f.device, highOnly(), 0, token).is(Err::INVALID_PARAM));
  f.config.nowMs = nullptr;
  CHECK(f.device.bind(f.config).ok());
  reject(highOnly(), Err::CLOCK_REQUIRED);
  CHECK(f.device.unbind().ok());
  reject(highOnly(), Err::NOT_BOUND);
}

void continuity(Model model) {
  Fixture equal(model);
  equal.image();
  equal.start(highOnly(), 0);
  const auto skipped = equal.finish(Err::OK);
  CHECK(skipped.program->skipped == 4 && !skipped.writePossible);
  equal.trace({{15}, {4}});

  Fixture volatileWrite(model);
  volatileWrite.image();
  volatileWrite.chip.armScratch(5);
  ScratchResult scratch;
  CHECK(volatileWrite.device.writeEepromScratch(1, 0x1234, TraceabilityLoss::ACKNOWLEDGE, scratch).ok());
  volatileWrite.bus.trace.clear();
  volatileWrite.start(highOnly(), 4);
  const auto prepared = volatileWrite.finish(Err::OK);
  CHECK(!prepared.program->skipped && prepared.program->selected == 4);
  volatileWrite.trace({{15}, {4}, {1, 6, 0x20}, {1}, {4}});

  Fixture changed(model);
  changed.image();
  changed.chip.words[8] ^= 1;
  changed.start(changed.full(), 0x1EE);
  const auto invalidated = changed.finish(Err::INVALID_CONFIG);
  CHECK(!invalidated.program->skipped && !invalidated.writePossible);
  CHECK(!changed.device.getSettingsSnapshot().startupReady);
  changed.trace(changed.four ? Frames{{15}, {5}, {6}, {7}, {8}} : Frames{{15}, {5}, {6}, {8}});
  const auto& original = invalidated.program->original;
  CHECK(original.failedPointer == 8 && original.wordCount == (changed.four ? 4 : 3));
  CHECK(original.words[original.wordCount - 1].raw == 0xABCC);

  Fixture incomplete(model);
  RegisterSnapshot scan;
  incomplete.bus.script.resize(9);
  incomplete.bus.script.back().receivedBytes = 1;
  CHECK(incomplete.device.readPowerOnImage(ReloadEvidence::SAME_TARGET_UNCHANGED, scan).is(Err::I2C_SHORT_TRANSFER));
  incomplete.bus.trace.clear();
  incomplete.start(highOnly(), 4);
  CHECK(!incomplete.finish(Err::OK).program->skipped);

  for (const auto raw : {0x4000, 0x8000, 0xC000}) {
    Fixture unsafe(model);
    unsafe.image();
    unsafe.chip.words[4] = static_cast<std::uint16_t>(raw);
    unsafe.start(highOnly(), 0);
    const auto result = unsafe.finish(raw == 0x4000 ? Err::MEASUREMENT_NOT_READY : Err::EEPROM_UNSAFE);
    unsafe.trace({{15}, {4}});
    CHECK(!result.writePossible && !result.program->skipped);
    CHECK(result.program->original.lock->raw == raw);
    if (raw & 0x8000) {
      unsafe.chip.words[4] = 0;
      CHECK(ProgramSteps::admitPreflight(unsafe.device, highOnly(), 100, unsafe.token).is(Err::EEPROM_UNSAFE));
    }
  }

  Fixture replaced(model);
  replaced.image();
  replaced.chip.words[15] = replaced.four ? 0x2117 : 0x3117;
  replaced.start(highOnly(), 0);
  const auto mismatch = replaced.finish(replaced.four ? Err::IDENTITY_MISMATCH : Err::INVALID_CONFIG);
  CHECK(!mismatch.writePossible && !mismatch.program->skipped);
  replaced.trace({{15}});
}

void shutdownBoundary(Model model) {
  for (const bool cancelled : {false, true}) {
    Fixture f(model);
    f.image();
    auto request = highOnly();
    ++request.settings.limits.highCounts;
    if (!cancelled) {
      f.bus.script.resize(3);
      f.bus.script.back().status = Status::Error(Err::I2C_NOT_STARTED, "refused before START");
    }
    f.start(request, 4);
    if (cancelled) {
      CHECK(f.step(2).inProgress());
      CHECK(f.device.cancel().is(Err::CANCELLED));
    }
    const auto result = f.finish(cancelled ? Err::CANCELLED : Err::I2C_NOT_STARTED);
    CHECK(!result.writePossible && result.callbackCount == (cancelled ? 2 : 3));
    std::uint8_t matches = 0;
    CHECK(f.device.comparePowerOnDefaults(highOnly().settings, 4, matches).ok() && matches == 4);
  }

  for (const auto outcome : {Err::OK, Err::I2C_TIMEOUT, Err::I2C_NOT_STARTED}) {
    Fixture f(model);
    CHECK(f.device.begin().ok());
    f.chip.words[1] |= 0xE000;
    RegisterObservation config;
    CHECK(f.device.readRegister(1, config).ok());
    const auto previous = f.device.getSettingsSnapshot();
    CHECK(previous.readyPending && previous.trust == ConfigTrust::VERIFIED);
    f.bus.trace.clear();
    f.bus.script.resize(3);
    if (outcome != Err::OK) {
      auto& fault = f.bus.script.back();
      fault.status = Status::Error(outcome, "shutdown fault");
      fault.failedWriteWord = 0x0620;
    }
    f.start(highOnly(), 4);
    if (outcome == Err::OK) {
      CHECK(f.step(3).inProgress());
      CHECK(f.device.cancel().is(Err::CANCELLED));
    }
    const auto result = f.finish(outcome == Err::OK ? Err::CANCELLED : outcome);
    f.trace({{15}, {4}, {1, 6, 0x20}});
    const auto after = f.device.getSettingsSnapshot();
    CHECK(after.desired.limits.highCounts == 24576 && after.desired.mode == Mode::CONTINUOUS);
    CHECK(after.verifiedGeneration == previous.verifiedGeneration);
    const auto alerts = f.device.getAlertStatus();
    CHECK(alerts.pendingHigh && alerts.pendingLow);
    if (outcome == Err::I2C_NOT_STARTED) {
      CHECK(!result.writePossible && result.writeRefusal && result.targetAttemptCount() == 2);
      CHECK(after.trust == ConfigTrust::VERIFIED && after.readyPending && !after.affectedFields);
      CHECK(!alerts.possibleLoss && f.chip.words[1] == 0x0220);
    } else {
      CHECK(result.writePossible && result.targetAttemptCount() == 3);
      CHECK(after.trust == ConfigTrust::DIRTY && !after.readyPending && after.affectedFields == 1);
      CHECK(after.dirtyReason == (outcome == Err::OK ? DirtyReason::PROGRAM_SHUTDOWN : DirtyReason::AMBIGUOUS_WRITE));
      CHECK(!after.config && !after.verificationReads && f.chip.words[1] == 0x0620);
      CHECK(alerts.possibleLoss && alerts.mixedOrUnknown && !alerts.thermHigh);
    }
  }
}

void busyVerification(Model model) {
  const Frames expected{{15}, {4}, {1, 6, 0x20}, {1}, {4}, {1}, {4}};
  for (std::size_t expiry = 0; expiry <= expected.size(); ++expiry) {
    Fixture f(model);
    f.image();
    auto request = highOnly();
    ++request.settings.limits.highCounts;
    f.expireAt = expiry;
    f.start(request, 4);
    if (expiry == 0 || expiry > 3) {
      CHECK(f.step(3).inProgress());
      f.chip.words[1] |= 0xF000;
      const auto status = f.step();
      f.chip.words[1] &= ~0x1000;
      if (expiry != 4) {
        CHECK(status.inProgress());
        CHECK(f.device.getOperationSnapshot().nextPollAtMs == f.tick + 2);
        CHECK(f.device.poll(0, 1).inProgress() && f.bus.trace.size() == 4);
      }
    }
    const auto result = f.finish(expiry ? Err::OPERATION_TIMEOUT : Err::OK);
    const auto count = expiry ? expiry : expected.size();
    f.trace(Frames(expected.begin(), expected.begin() + count));
    CHECK(result.writePossible == (count >= 3));
    CHECK(f.device.configTrust() == (count >= 3 ? ConfigTrust::DIRTY : ConfigTrust::UNKNOWN));
    if (count >= 4) {
      CHECK(result.observedFlags == 0xE000 && result.readClearMask == 0xE000);
      CHECK(f.device.getAlertStatus().lastConfigSource == ConfigReadSource::PROGRAM);
    }
  }
  for (const auto wrong : {0x0220, 0x0E20, 0x0A20, 0x0420}) {
    Fixture f(model);
    f.start(highOnly(), 4);
    CHECK(f.step().inProgress() && f.step(2).inProgress());
    f.chip.words[1] = static_cast<std::uint16_t>(wrong);
    CHECK(f.finish(Err::CONFIG_MISMATCH).writePossible);
    f.trace({{15}, {4}, {1, 6, 0x20}, {1}});
  }
}

void interruptedGuards(Model model) {
  for (const bool renew : {false, true}) {
    for (const auto outcome : {Err::OK, Err::EEPROM_UNSAFE, Err::CANCELLED, Err::OPERATION_TIMEOUT}) {
      Fixture f(model);
      f.start(highOnly(), 4, 10);
      CHECK(f.step().inProgress() && f.step(2).inProgress());
      if (renew) f.chip.words[1] |= 0x1000;
      CHECK(f.step().inProgress());
      f.chip.words[1] &= ~0x1000;
      Frames expected{{15}, {4}, {1, 6, 0x20}, {1}};
      if (outcome == Err::CANCELLED) {
        CHECK(f.device.cancel().is(Err::CANCELLED));
      } else {
        f.chip.words[4] = 0x4000;
        // The CONFIG BUSY path already spent one two-tick wait.
        const unsigned polls = outcome == Err::OPERATION_TIMEOUT ? (renew ? 2 : 3) : 1;
        for (unsigned i = 0; i < polls; ++i) {
          expected.push_back({4});
          const auto status = f.step();
          if (i + 1 == polls && outcome == Err::OPERATION_TIMEOUT) {
            CHECK(status.is(Err::OPERATION_TIMEOUT));
          } else {
            CHECK(status.inProgress() && f.device.getOperationSnapshot().nextPollAtMs == f.tick + 2);
          }
        }
        if (outcome != Err::OPERATION_TIMEOUT) {
          f.chip.words[4] = outcome == Err::OK ? 0 : 0x8000;
          expected.push_back({4});
          if (outcome == Err::OK && renew) expected.insert(expected.end(), {{1}, {4}});
        }
      }
      const auto result = f.finish(outcome);
      CHECK(result.writePossible && f.device.configTrust() == ConfigTrust::DIRTY);
      CHECK(f.device.getSettingsSnapshot().eepromUnsafe == (outcome == Err::EEPROM_UNSAFE));
      f.trace(expected);
    }
  }
}

void startupAndFaults(Model model) {
  Fixture f(model);
  f.tick = UINT32_MAX - 2;
  f.start(highOnly(), 4);
  CHECK(f.step().inProgress() && f.device.getOperationSnapshot().nextPollAtMs == 1);
  f.tick = 0;
  CHECK(f.device.poll(0, 1).inProgress());
  f.trace({{15}});
  CHECK(f.finish(Err::OK).writePossible);
  f.trace({{15}, {4}, {1, 6, 0x20}, {1}, {4}});

  Fixture shortWait(model);
  shortWait.start(shortWait.full(), 0x01EE, 4);
  CHECK(!shortWait.finish(Err::OPERATION_TIMEOUT).writePossible);
  shortWait.trace({{15}});

  if (!f.four) {
    Fixture reset(model);
    CHECK(reset.device.resetUnverified().ok());
    CHECK(reset.device.bind(reset.config).ok());
    reset.bus.trace.clear();
    reset.tick = 0;  // A new clock epoch cannot inherit elapsed reset time.
    reset.start(highOnly(), 4);
    CHECK(reset.step().inProgress() && reset.device.getOperationSnapshot().nextPollAtMs == 3);
    reset.trace({});
    CHECK(reset.step().inProgress() && reset.device.getOperationSnapshot().nextPollAtMs == 7);
    reset.trace({{15}});
    CHECK(reset.finish(Err::OK).writePossible);
    reset.trace({{15}, {4}, {1, 6, 0x20}, {1}, {4}});
  }

  const std::size_t words = f.four ? 4 : 3;
  for (std::size_t i = 1; i <= words + 5; ++i) {
    if (i == words + 3) continue;  // Shutdown failures have separate attempt checks.
    Fixture partial(model);
    partial.bus.script.resize(i);
    partial.bus.script.back().receivedBytes = 1;
    partial.start(partial.full(), 0x01EE);
    const auto result = partial.finish(Err::I2C_SHORT_TRANSFER);
    CHECK(result.callbackCount == i && result.writePossible == (i > words + 3));
    CHECK(partial.device.healthSnapshot().totalFailures == 1);
    const auto count = i == 1 ? 0 : (i <= words + 1 ? i - 2 : words);
    CHECK(result.program->original.wordCount == count);
    CHECK(result.possibleReadClearMask == (i == words + 4 ? 0xE000 : 0));
  }
}

}  // namespace

int main() {
  for (auto model : {Model::TMP116, Model::TMP116N, Model::TMP117, Model::TMP117M, Model::TMP117N, Model::TMP119}) {
    admission(model);
    plans(model);
    continuity(model);
    shutdownBoundary(model);
    busyVerification(model);
    interruptedGuards(model);
    startupAndFaults(model);
  }
}
