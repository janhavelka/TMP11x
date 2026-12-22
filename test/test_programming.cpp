#include "RegisterTransport.h"
#include "support/FakeTmp11xDevice.h"

#include <cstdio>
#include <cstdlib>
#include <vector>

namespace TMP11x::detail {

struct OperationTestAccess {
  static const auto& session(const TMP11x& device) { return device._session; }
  static void grantTransfer(TMP11x& device, bool grant) { device._job.transferAvailable = grant; }
};

}  // namespace TMP11x::detail

namespace {

using namespace ::TMP11x;
using namespace ::TMP11x::test;
using detail::OperationTestAccess;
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
  bool expireAfterIdle = false;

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
    config.i2cWrite = [](std::uint8_t a, const std::uint8_t* tx, std::size_t n, std::uint32_t ms, void* ctx) {
      auto& bus = *static_cast<FakeTmp11xBus*>(ctx);
      CHECK(n == 3 && tx[0] != 4);
      CHECK(bus.trace.empty() || bus.trace.back().tx != std::vector<std::uint8_t>{4} ||
            !(bus.trace.back().rx.at(0) & 0x80));
      return FakeTmp11xBus::write(a, tx, n, ms, ctx);
    };
    config.i2cScratchWrite = [](std::uint8_t a, const std::uint8_t* tx, std::size_t n, std::uint32_t ms, void* ctx) {
      CHECK(n == 3 && tx[0] == 5 && tx[1] == 0x12 && tx[2] == 0x34);
      return FakeTmp11xBus::write(a, tx, n, ms, ctx);
    };
    config.i2cSessionWrite = [](std::uint8_t a, const std::uint8_t* tx, std::size_t n, std::uint32_t ms, void* ctx) {
      const auto& guard = static_cast<FakeTmp11xBus*>(ctx)->trace.back();
      CHECK(n == 3 && guard.tx == std::vector<std::uint8_t>{4} && guard.rx.size() == 2);
      CHECK((guard.rx[0] & 0xC0) == (tx[0] == 4 ? 0 : 0x80));
      return FakeTmp11xBus::write(a, tx, n, ms, ctx);
    };
    config.i2cGeneralCall = FakeTmp11xBus::generalCall;
    bus.allowGeneralCall = true;
    config.timeUser = this;
    config.nowMs = [](void* user) {
      auto& f = *static_cast<Fixture*>(user);
      if (f.expireAt && f.bus.trace.size() == f.expireAt) f.tick += 1000;
      if (f.expireAfterIdle && f.bus.trace.size() == 9) return f.tick++;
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
    CHECK(device.startProgram(request, UINT32_MAX, timeout, token).inProgress());
    CHECK(device.getOperationSnapshot().kind == OperationKind::PROGRAM);
    CHECK(device.poll(0, 0).inProgress() && bus.trace.empty());
    OperationToken second;
    CHECK(device.startProgram(request, UINT32_MAX, timeout, second).is(Err::BUSY));
    CHECK(!second.issuer && device.invalidateDeviceState().is(Err::BUSY));
  }

  Status step(std::uint8_t allowance = 1) {
    const auto at = device.getOperationSnapshot().nextPollAtMs;
    if (at) {
      chip.advanceMs(*at - tick);
      tick = *at;
    }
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
    const auto& plan = *result.program;
    const auto& session = OperationTestAccess::session(device);
    CHECK(bool(session) == plan.lastPossibleWriteMs.has_value());
    if (session) {
      CHECK(session->lastPossibleWriteMs == plan.lastPossibleWriteMs && session->issued == plan.issued);
      CHECK(session->awaitingReload == plan.awaitingReload && session->powerCycleRequired == plan.powerCycleRequired);
      CHECK(device.getSettingsSnapshot().eepromUnsafe && !device.isInitialized());
    }
    for (unsigned p = 0; p < chip.cycles.size(); ++p) {
      CHECK(chip.cycles[p] <= ((plan.issued >> p) & 1u));
      if ((plan.completed >> p) & 1u) CHECK(chip.cycles[p] == 1);
    }
    return result;
  }

  void trace(const Frames& expected) const {
    CHECK(expected.size() == bus.trace.size());
    for (std::size_t i = 0; i < expected.size(); ++i) {
      const auto& frame = bus.trace[i];
      CHECK(frame.tx == expected[i] && frame.address == 0x49 && frame.timeoutMs && frame.timeoutMs <= 50);
      CHECK(frame.txLen == expected[i].size() && frame.combinedRead == (expected[i].size() == 1));
      CHECK(frame.rxLen == (frame.combinedRead ? 2u : 0u));
    }
  }

  GeneralCallResult reset() {
    Device* list[]{&device};
    return generalCallReset(config, list, 1);
  }

  Status idle() {
    Device* list[]{&device};
    return device.verifyProgrammingIdle(list, 1);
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

const Frames highTrace{{15}, {4}, {1, 6, 0x20}, {1}, {4}, {4, 0x80, 0}, {4}, {2, 0x12, 0}, {4}};

// Literal wire order for full(), up to and including the last locked guard.
Frames fullPreflight(Model model) {
  const bool four = model == Model::TMP116 || model == Model::TMP116N;
  Frames frames = four ? Frames{{15}, {5}, {6}, {7}, {8}} : Frames{{15}, {5}, {6}, {8}};
  frames.insert(frames.end(), {{4}, {1, 6, 0x20}, {1}, {4}});
  return frames;
}

const Frames fullWrites{{1, 6, 0x20}, {2, 0x12, 0}, {3, 0xFE, 0}, {5, 0x12, 0x34},
                        {6, 0, 0}, {7, 0xFF, 0xFE}, {8, 0xAB, 0xCD}};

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
      if (!allMatch) {
        frames.insert(frames.end(), {{1, 6, 0x20}, {1}, {4}, {4, 0x80, 0}, {4}});
        if (!image) frames.insert(frames.end(), {{1, 6, 0x20}, {4}, {2, 0x12, 0}, {4}});
        frames.insert(frames.end(), {{3, 0xFF, 0xFF}, {4}});
        if (!change) frames[frames.size() - 2] = {3, 0xFE, 0};
        if (!image) frames.insert(frames.end(), {{5, 0x12, 0x34}, {4}});
        frames.insert(frames.end(), {{6, 0xA5, 0x5A}, {4}});
        if (!change) frames[frames.size() - 2] = {6, 0, 0};
        if (!image) frames.insert(frames.end(), {{7, 0xFF, 0xFE}, {4}, {8, 0xAB, 0xCD}, {4}});
      }
      f.trace(frames);
      CHECK(plan.issued == (image ? (change ? 0x48 : 0) : 0x01EE));
      CHECK(plan.completed == plan.issued && !plan.ambiguous && !plan.failed);
      CHECK(plan.awaitingReload == !allMatch && !plan.powerCycleRequired);
      CHECK(f.tick == (image ? (change ? 16u : 0u) : 60u) + original.identityAtMs.value());
      CHECK(f.chip.words[4] == (allMatch ? 0 : 0x8000));
      CHECK((*f.chip.generalCallImage)[3] == (change ? 0xFFFF : 0xFE00));
      CHECK((*f.chip.generalCallImage)[6] == (change ? 0xA55A : 0));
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
  CHECK((*f.chip.generalCallImage)[7] == (f.four ? 0 : 0xFFFE));
  CHECK((*f.chip.generalCallImage)[8] == (f.four ? 0xABCD : 0));
  CHECK(f.device.bind(f.config).ok());
  CHECK(f.reset().status.is(Err::EEPROM_UNSAFE));  // Even a direct rebind loses timed permission.
  f.automatic = true;
  CHECK(f.idle().ok() && f.reset().aggregateAck() && f.chip.words[4] == 0);
  CHECK(f.device.invalidateDeviceState().ok() && f.device.recover().is(Err::EEPROM_UNSAFE));
  CHECK(f.reset().status.is(Err::EEPROM_UNSAFE));
}

void admission(Model model) {
  Fixture f(model);
  OperationToken token{&f.device, 23};
  const auto reject = [&](const ProgramRequest& request, Err error) {
    CHECK(f.device.startProgram(request, UINT32_MAX, 100, token).is(error));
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
  CHECK(f.device.startProgram(highOnly(), UINT32_MAX, 0, token).is(Err::INVALID_PARAM));
  auto disabled = f.config;
  disabled.i2cSessionWrite = nullptr;
  CHECK(f.device.bind(disabled).ok());
  reject(highOnly(), Err::UNSUPPORTED);
  f.config.nowMs = nullptr;
  CHECK(f.device.bind(f.config).ok());
  reject(highOnly(), Err::CLOCK_REQUIRED);
  CHECK(f.device.unbind().ok());
  reject(highOnly(), Err::NOT_BOUND);
}

void synchronousProgramming(Model model) {
  Fixture f(model);
  OperationResult result;
  const auto high = highOnly();
  const auto programHigh = [&] {
    return f.device.programPowerOnDefaults(high.settings, high.fields, result);
  };
  const auto freeSlot = [&] {
    CHECK(f.device.getOperationSnapshot().state == OperationState::FREE);
    CHECK(result.kind == OperationKind::PROGRAM && result.callbackCount == f.bus.trace.size());
    OperationResult duplicate;
    CHECK(f.device.takeResult(result.token, duplicate).is(Err::RESULT_NOT_AVAILABLE));
  };

  f.config.operationTimeoutMs = 1;
  CHECK(f.device.bind(f.config).ok());
  CHECK(programHigh().is(Err::OPERATION_TIMEOUT));
  CHECK(result.status.is(Err::OPERATION_TIMEOUT) && result.program && !result.writePossible);
  CHECK(f.bus.trace.empty());
  freeSlot();

  f.config.operationTimeoutMs = 1000;
  f.config.nowMs = [](void* user) {
    auto& owner = *static_cast<Fixture*>(user);
    owner.chip.advanceMs(1);
    return owner.tick++;
  };
  CHECK(f.device.bind(f.config).ok());
  f.image();
  CHECK(programHigh().ok());
  CHECK(result.program && result.program->skipped == 4 && !result.writePossible);
  f.trace({{15}, {4}});
  freeSlot();

  f.bus.trace.clear();
  CHECK(f.device.startProgram(high, 0, 100, f.token).inProgress());
  CHECK(programHigh().is(Err::BUSY) && f.device.operationActive());
  CHECK(f.device.cancel().is(Err::CANCELLED));
  CHECK(programHigh().is(Err::BUSY) && f.device.resultPending());
  CHECK(f.device.takeResult(f.token, result).ok() && result.status.is(Err::CANCELLED));
  auto request = f.full();
  request.consent = TraceabilityLoss::REFUSE;
  CHECK(f.device.programPowerOnDefaults(request, result).is(Err::INVALID_PARAM));
  CHECK(result.status.is(Err::INVALID_PARAM) && !result.program && !result.token.issuer);
  CHECK(f.bus.trace.empty());
  freeSlot();

  request.consent = TraceabilityLoss::ACKNOWLEDGE;
  request.data[0] = 0x5678;
  request.settings.limits.highCounts = 0x1201;
  f.chip.armSession(0x24);
  CHECK(f.device.programPowerOnDefaults(request, result).ok());
  CHECK(result.status.ok() && result.writePossible && result.program && result.program->awaitingReload);
  CHECK(result.program->issued == 0x24 && result.program->completed == 0x24 && result.program->skipped == 0x1CA);
  CHECK(result.program->original.words[0].raw == 0x1234 && f.chip.cycles[2] == 1 && f.chip.cycles[5] == 1);
  Frames frames = f.four ? Frames{{15}, {5}, {6}, {7}, {8}} : Frames{{15}, {5}, {6}, {8}};
  frames.insert(frames.end(), {{4}, {1, 6, 0x20}, {1}, {4}, {4, 0x80, 0}, {4},
                               {2, 0x12, 1}, {4}, {5, 0x56, 0x78}, {4}});
  f.trace(frames);
  freeSlot();
  f.bus.trace.clear();
  CHECK(programHigh().is(Err::EEPROM_UNSAFE) && f.bus.trace.empty());
  f.chip.powerOn();
  ProgramVerification out;
  CHECK(f.device.verifyProgrammingReload(ProgramReload::SAME_UNIT_POWER_CYCLE, out).ok());
  CHECK(out.checked == 0x24 && out.words[5] == 0x5678);
  f.trace({{15}, {4}, {2}, {5}});

  f.bus.trace.clear();
  f.bus.script.resize(8);
  f.bus.script.back().status = Status::Error(Err::I2C_TIMEOUT, "Lost THIGH ACK");
  f.bus.script.back().failedWriteWord = 0x1200;
  f.chip.armSession(4);
  CHECK(programHigh().is(Err::I2C_TIMEOUT));
  CHECK(result.status.is(Err::I2C_TIMEOUT) && result.program && result.program->powerCycleRequired);
  CHECK(result.program->issued == 4 && result.program->failed == 4 && result.program->ambiguous == 4);
  f.trace(Frames(highTrace.begin(), highTrace.end() - 1));
  freeSlot();
  CHECK(f.reset().status.is(Err::EEPROM_UNSAFE));

  Fixture stuck(model);
  stuck.config.operationTimeoutMs = 60;
  stuck.config.nowMs = f.config.nowMs;
  CHECK(stuck.device.bind(stuck.config).ok());
  stuck.chip.programMs = 100;
  stuck.chip.armSession(4);
  CHECK(stuck.device.programPowerOnDefaults(high.settings, high.fields, result).is(Err::OPERATION_TIMEOUT));
  CHECK(result.status.is(Err::OPERATION_TIMEOUT) && result.program && result.program->powerCycleRequired);
  CHECK(result.program->issued == 4 && result.program->failed == 4 && !result.program->completed);
  CHECK(!result.program->ambiguous && !result.program->awaitingReload && stuck.chip.cycles[2] == 1);
  CHECK(stuck.device.getOperationSnapshot().state == OperationState::FREE);
  CHECK(stuck.bus.trace.size() > highTrace.size() && result.callbackCount == stuck.bus.trace.size());
  for (std::size_t i = 8; i < stuck.bus.trace.size(); ++i) {
    CHECK(stuck.bus.trace[i].tx == std::vector<std::uint8_t>{4} && stuck.bus.trace[i].rx.at(0) == 0xC0);
  }
  CHECK(stuck.reset().status.is(Err::EEPROM_UNSAFE));
  stuck.chip.advanceMs(100);
  CHECK(stuck.idle().ok() && stuck.reset().status.is(Err::EEPROM_UNSAFE));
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
  volatileWrite.trace(highTrace);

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
  incomplete.trace({{15}, {4}, {1}, {2}, {3}, {5}, {6}, {7}, {8}});
  CHECK(scan.failedPointer == 8 && scan.wordCount == 8);
  incomplete.bus.trace.clear();
  incomplete.start(highOnly(), 4);
  CHECK(!incomplete.finish(Err::OK).program->skipped);
  incomplete.trace(highTrace);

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
      CHECK(unsafe.device.startProgram(highOnly(), UINT32_MAX, 100, unsafe.token).is(Err::EEPROM_UNSAFE));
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

void oneShotImage(Model model) {
  Fixture continuous(model);
  continuous.chip.words[1] = 0x0A20;  // MOD=10 and MOD=00 both mean continuous.
  continuous.image();
  continuous.chip.words[1] = 0x0220;
  RegisterObservation word;
  CHECK(continuous.device.readRegister(1, word).ok() && word.raw == 0x0220);
  std::uint8_t matches = 0;
  CHECK(continuous.device.comparePowerOnDefaults({}, 1, matches).ok() && matches == 1);

  for (const bool duringCapture : {true, false}) {
    Fixture f(model);
    f.image();
    ProgramRequest request;
    request.settings = f.full().settings;
    request.fields = 1;
    if (!duringCapture) CHECK(f.device.adopt(request.settings).ok());
    f.chip.words[1] = 0xEE20;  // Same stored bits as shutdown, but MOD=11 requires a write.
    if (duringCapture) {
      RegisterSnapshot scan;
      CHECK(f.device.readPowerOnImage(ReloadEvidence::SAME_TARGET_UNCHANGED, scan).is(Err::INVALID_CONFIG));
      f.trace({{15}, {4}, {1}});
      CHECK(scan.failedPointer == 1 && scan.wordCount == 3);
      CHECK(scan.words[2].raw == 0xEE20 && scan.words[2].readClearMask == 0xE000);
    } else {
      ConfigurationObservation config;
      CHECK(f.device.readConfiguration(config).ok() && config.raw == 0xEE20);
      CHECK(!config.triggerReady && f.device.configTrust() == ConfigTrust::DIRTY);
    }
    const auto alerts = f.device.getAlertStatus();
    CHECK(alerts.pendingHigh && alerts.pendingLow && f.chip.words[1] == 0x0E20);
    matches = 0xFF;
    CHECK(f.device.comparePowerOnDefaults(request.settings, 1, matches).is(Err::RESULT_NOT_AVAILABLE));
    CHECK(matches == 0);

    // Without an image PROGRAM cannot finish by skipping the selected CONFIG.
    f.bus.trace.clear();
    f.start(request, 0);
    CHECK(f.step(2).inProgress());
    CHECK(f.device.cancel().is(Err::CANCELLED));
    const auto result = f.finish(Err::CANCELLED);
    CHECK(!result.program->skipped && !result.writePossible);
    f.trace({{15}, {4}});
  }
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
    auto frames = Frames(expected.begin(), expected.begin() + count);
    if (!expiry) frames.insert(frames.end(), {{4, 0x80, 0}, {4}, {2, 0x12, 1}, {4}});
    f.trace(frames);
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

void partialThermDefaults(Model model) {
  Fixture f(model);
  f.chip.words[1] = 0x0630;  // Stored THERM, TLOW = -512.
  f.image();
  auto request = highOnly();  // Unselected ALERT cannot override the stored mode.
  request.settings.limits.highCounts = -513;
  CHECK(f.device.startProgram(request, 0, 100, f.token).is(Err::INVALID_CONFIG));
  CHECK(!f.token.issuer && f.bus.trace.empty());
  request.settings.limits.highCounts = -512;
  f.start(request, 4);
  CHECK(f.finish(Err::OK).program->completed == 4);

  Fixture crossed(model);
  crossed.chip.words[2] = 0xFDFF;  // Legal in ALERT, inverted in THERM.
  crossed.image();
  request = {};
  request.fields = 1;
  request.settings.mode = Mode::SHUTDOWN;
  request.settings.alertMode = AlertMode::THERM;
  OperationResult result;
  CHECK(crossed.device.programPowerOnDefaults(request, result).is(Err::INVALID_CONFIG));
  CHECK(!result.program && crossed.bus.trace.empty());
  request.settings.alertMode = AlertMode::ALERT;
  crossed.start(request, 0);
  CHECK(crossed.finish(Err::OK).program->skipped == 2);
}

void interruptedGuards(Model model) {
  // After BUSY in CONFIG, each new observation must complete before unlock.
  const Frames renewed{{15}, {4}, {1, 6, 0x20}, {1}, {4}, {1}, {4}};
  for (std::size_t fail = 5; fail <= renewed.size(); ++fail) {
    Fixture f(model);
    f.bus.script.resize(fail);
    f.bus.script.back().receivedBytes = 1;
    f.start(highOnly(), 4);
    CHECK(f.step().inProgress() && f.step(2).inProgress());
    f.chip.words[1] |= 0x1000;
    CHECK(f.step().inProgress());
    f.chip.words[1] &= ~0x1000;
    const auto result = f.finish(Err::I2C_SHORT_TRANSFER);
    f.trace(Frames(renewed.begin(), renewed.begin() + fail));
    CHECK(result.writePossible && !result.program->unlockStatus && !result.program->issued);
    CHECK(result.possibleReadClearMask == (fail == 6 ? 0xE000 : 0));
    CHECK(f.device.configTrust() == ConfigTrust::DIRTY);
  }

  for (const bool renew : {false, true}) {
    for (const auto outcome : {Err::OK, Err::EEPROM_UNSAFE, Err::CANCELLED, Err::OPERATION_TIMEOUT}) {
      Fixture f(model);
      f.start(highOnly(), 4, outcome == Err::OK ? 100 : 10);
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
          if (outcome == Err::OK) expected.insert(expected.end(), {{1}, {4}});
        }
      }
      const auto result = f.finish(outcome);
      CHECK(result.writePossible && f.device.configTrust() == ConfigTrust::DIRTY);
      if (outcome == Err::OK) expected.insert(expected.end(), {{4, 0x80, 0}, {4}, {2, 0x12, 0}, {4}});
      CHECK(f.device.getSettingsSnapshot().eepromUnsafe == (outcome == Err::EEPROM_UNSAFE || outcome == Err::OK));
      f.trace(expected);
    }
  }
  // A busy final guard can separate the shutdown proof from a changed mode.
  Fixture changed(model);
  changed.start(highOnly(), 4);
  CHECK(changed.step().inProgress() && changed.step(3).inProgress());
  changed.chip.words[4] = 0x4000;
  CHECK(changed.step().inProgress());
  changed.chip.words[4] = 0;
  changed.chip.words[1] = 0x0220;
  CHECK(!changed.finish(Err::CONFIG_MISMATCH).program->unlockStatus);
  changed.trace({{15}, {4}, {1, 6, 0x20}, {1}, {4}, {4}, {1}});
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
  f.trace(highTrace);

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
    reset.trace(highTrace);
  }

  const std::size_t words = f.four ? 4 : 3;
  const auto preflight = fullPreflight(model);
  for (std::size_t i = 1; i <= preflight.size(); ++i) {
    if (i == words + 3) continue;  // Shutdown failures have separate attempt checks.
    Fixture partial(model);
    partial.bus.script.resize(i);
    partial.bus.script.back().receivedBytes = 1;
    partial.start(partial.full(), 0x01EE);
    const auto result = partial.finish(Err::I2C_SHORT_TRANSFER);
    partial.trace(Frames(preflight.begin(), preflight.begin() + i));
    CHECK(!result.program->unlockStatus && !result.program->issued);
    CHECK(result.callbackCount == i && result.writePossible == (i > words + 3));
    CHECK(partial.device.healthSnapshot().totalFailures == 1);
    const auto count = i == 1 ? 0 : (i <= words + 1 ? i - 2 : words);
    CHECK(result.program->original.wordCount == count);
    CHECK(result.possibleReadClearMask == (i == words + 4 ? 0xE000 : 0));
  }
}

void interruptedUnlock(Model model) {
  for (const auto outcome : {Err::I2C_NOT_STARTED, Err::I2C_TIMEOUT, Err::CANCELLED, Err::I2C_SHORT_TRANSFER,
                             Err::EEPROM_UNSAFE}) {
    Fixture f(model);
    f.tick = UINT32_MAX - 3;
    f.bus.script.resize(6);
    auto& unlock = f.bus.script.back();
    if (outcome == Err::I2C_NOT_STARTED || outcome == Err::I2C_TIMEOUT) {
      unlock.status = Status::Error(outcome, "unlock fault");
      unlock.failedWriteWord = 0x8000;
    }
    if (outcome == Err::I2C_SHORT_TRANSFER) f.bus.script.emplace_back().receivedBytes = 1;
    if (outcome == Err::EEPROM_UNSAFE) unlock.ignoreSuccessfulWrite = true;
    f.start(highOnly(), 4);
    if (outcome == Err::CANCELLED) {
      CHECK(f.step().inProgress() && f.step(5).inProgress());
      CHECK(f.device.cancel().is(Err::CANCELLED));
      CHECK(f.idle().is(Err::BUSY) && f.reset().status.is(Err::BUSY));
    }
    const auto result = f.finish(outcome);
    const auto& plan = *result.program;
    CHECK(!plan.issued && !plan.completed && !plan.failed && !plan.awaitingReload && !plan.powerCycleRequired);
    CHECK(plan.unlockStatus && plan.unlockStatus->is(outcome == Err::I2C_TIMEOUT || outcome == Err::I2C_NOT_STARTED
                                                        ? outcome : Err::OK));
    const auto count = outcome == Err::I2C_SHORT_TRANSFER || outcome == Err::EEPROM_UNSAFE ? 7u : 6u;
    f.trace(Frames(highTrace.begin(), highTrace.begin() + count));
    if (outcome == Err::I2C_NOT_STARTED) {
      CHECK(result.writeRefusal && result.targetAttemptCount() == 5 && !plan.lastPossibleWriteMs);
      CHECK(!f.device.getSettingsSnapshot().eepromUnsafe && f.device.configTrust() == ConfigTrust::DIRTY);
      CHECK(f.reset().aggregateAck());
      continue;
    }
    CHECK(plan.lastPossibleWriteMs == 0 && result.targetAttemptCount() == count);
    CHECK(f.device.end().ok() && f.device.unbind().ok());
    auto other = f.config;
    other.i2cAddress = 0x48;
    CHECK(f.device.bind(other).ok() && f.idle().is(Err::INVALID_CONFIG));
    CHECK(f.device.bind(f.config).ok() && f.device.invalidateDeviceState().ok());
    CHECK(f.device.recover().is(Err::EEPROM_UNSAFE) && f.device.probe().is(Err::EEPROM_UNSAFE));
    AlertResponse reply;
    Device* participants[]{&f.device};
    f.config.i2cReceive = FakeTmp11xBus::receive;
    const auto scan = scanAlertResponses(f.config, participants, 1, &reply, 1);
    CHECK(scan.status.is(Err::EEPROM_UNSAFE) && !scan.callbackCount);
    CHECK(f.reset().status.is(Err::EEPROM_UNSAFE));
    ScratchResult scratch;
    CHECK(f.device.writeEepromScratch(1, 0, TraceabilityLoss::ACKNOWLEDGE, scratch).is(Err::EEPROM_UNSAFE));
    CHECK(f.device.startProgram(highOnly(), UINT32_MAX, 100, f.token).is(Err::EEPROM_UNSAFE));
    CHECK(f.bus.trace.size() == count);
    f.automatic = true;
    Device alias;
    CHECK(alias.bind(f.config).ok());
    Device* aliases[]{&alias, &f.device};
    CHECK(f.device.verifyProgrammingIdle(aliases, 1).is(Err::INVALID_PARAM));
    CHECK(verifyGeneralCallIdle(aliases, 2).ok());
    CHECK(generalCallReset(f.config, aliases, 2).status.is(Err::EEPROM_UNSAFE));
    f.bus.script.emplace_back().receivedBytes = 1;
    CHECK(f.idle().is(Err::I2C_SHORT_TRANSFER) && f.reset().status.is(Err::EEPROM_UNSAFE));
    const auto start = f.tick;
    CHECK(f.device.verifyProgrammingIdle(aliases, 2).ok());
    CHECK(f.tick - start >= 8 && f.bus.trace.back().tx == std::vector<std::uint8_t>{4});
    CHECK(generalCallReset(f.config, aliases, 2).aggregateAck());
    const auto& saved = *OperationTestAccess::session(f.device);
    CHECK(saved.awaitingReload && !saved.issued && saved.lastPossibleWriteMs == 0);
    CHECK(f.device.getSettingsSnapshot().eepromUnsafe);
  }
}

void writeFailures(Model model) {
  auto frames = fullPreflight(model);
  frames.insert(frames.end(), {{4, 0x80, 0}, {4}});
  std::uint16_t prior = 0;
  for (const auto& write : fullWrites) {
    const auto pointer = write[0];
    frames.push_back(write);
    for (const auto outcome : {Err::I2C_NOT_STARTED, Err::I2C_TIMEOUT, Err::I2C_NACK_DATA}) {
      Fixture f(model);
      f.bus.script.resize(frames.size());
      auto& fault = f.bus.script.back();
      fault.status = Status::Error(outcome, "word fault");
      if (outcome == Err::I2C_TIMEOUT) fault.failedWriteWord = 0xA55A;
      f.start(f.full(), 0x1EE);
      const auto result = f.finish(outcome, 32);
      const auto& plan = *result.program;
      const bool refused = outcome == Err::I2C_NOT_STARTED;
      const auto mask = 1u << pointer;
      f.trace(frames);
      CHECK(plan.completed == prior && plan.failed == mask && !plan.awaitingReload);
      CHECK(plan.ambiguous == (refused ? 0 : mask) && plan.issued == (prior | plan.ambiguous));
      CHECK(plan.powerCycleRequired == !refused && bool(result.writeRefusal) == refused);
      CHECK(f.chip.cycles[pointer] == (outcome == Err::I2C_TIMEOUT ? 1u : 0u));
      CHECK(plan.lastPossibleWriteMs == (refused && prior ? f.tick - 8 : f.tick));
      CHECK(f.reset().status.is(Err::EEPROM_UNSAFE));
      f.chip.advanceMs(100);
      f.automatic = true;
      CHECK(f.idle().ok());
      const auto& saved = *OperationTestAccess::session(f.device);
      CHECK(saved.awaitingReload && saved.issued == plan.issued && saved.ambiguous == plan.ambiguous);
      if (refused) CHECK(f.reset().aggregateAck());
      else CHECK(f.reset().status.is(Err::EEPROM_UNSAFE) && !f.reset().attempted());
    }
    prior |= 1u << pointer;
    frames.push_back({4});
  }
}

void busyAndLoss(Model model) {
  for (const bool expire : {false, true}) {
    Fixture f(model);
    f.chip.programMs = 11;
    f.tick = UINT32_MAX - 7;
    f.start(highOnly(), 4, expire ? 16 : 17);
    CHECK(f.step().inProgress() && f.step(7).inProgress());
    CHECK(f.device.getOperationSnapshot().nextPollAtMs == 4);
    f.tick += 7;
    f.chip.advanceMs(7);
    CHECK(f.device.poll(0, 1).inProgress() && f.bus.trace.size() == 8);
    CHECK(f.step().inProgress() && f.device.getOperationSnapshot().nextPollAtMs == 6);
    CHECK(f.device.poll(0, 1).inProgress() && f.bus.trace.size() == 9);
    const auto result = f.finish(expire ? Err::OPERATION_TIMEOUT : Err::OK);
    const auto& plan = *result.program;
    auto frames = highTrace;
    frames.push_back({4});
    if (!expire) frames.push_back({4});
    f.trace(frames);
    CHECK(plan.issued == 4 && plan.completed == (expire ? 0 : 4) && plan.failed == (expire ? 4 : 0));
    CHECK(plan.lastPossibleWriteMs == UINT32_MAX - 3 && !plan.ambiguous);
    CHECK(plan.powerCycleRequired == expire && plan.awaitingReload != expire);
    if (expire) {
      f.automatic = true;
      CHECK(f.reset().status.is(Err::EEPROM_UNSAFE));
      CHECK(f.idle().is(Err::MEASUREMENT_NOT_READY));
      f.chip.advanceMs(1);
      CHECK(f.idle().ok() && f.reset().status.is(Err::EEPROM_UNSAFE));
    }
  }

  for (const auto error : {Err::EEPROM_UNSAFE, Err::CANCELLED, Err::OPERATION_TIMEOUT, Err::I2C_SHORT_TRANSFER}) {
    Fixture f(model);
    auto pair = highOnly();
    pair.fields |= 2;
    f.start(pair, 0x0C);
    CHECK(f.step().inProgress() && f.step(7).inProgress());
    if (error == Err::EEPROM_UNSAFE) f.chip.words[4] &= ~0x8000;
    if (error == Err::CANCELLED) CHECK(f.device.cancel().is(error));
    if (error == Err::OPERATION_TIMEOUT) {
      f.tick = 100;
      CHECK(f.device.poll(0, 0).is(error));
    }
    if (error == Err::I2C_SHORT_TRANSFER) f.bus.script.emplace_back().receivedBytes = 1;
    const auto result = f.finish(error);
    const bool stoppedBeforeRead = error == Err::CANCELLED || error == Err::OPERATION_TIMEOUT;
    f.trace(Frames(highTrace.begin(), highTrace.end() - (stoppedBeforeRead ? 1 : 0)));
    CHECK(result.program->issued == 4 && !result.program->completed && result.program->failed == 4);
    CHECK(result.program->powerCycleRequired == (error == Err::OPERATION_TIMEOUT));
    CHECK(!result.program->awaitingReload && !f.chip.cycles[3]);
    CHECK(f.reset().status.is(Err::EEPROM_UNSAFE));
  }
}

void sessionDeadlines(Model model) {
  for (std::size_t expiry = 6; expiry <= highTrace.size(); ++expiry) {
    Fixture f(model);
    f.expireAt = expiry;
    f.start(highOnly(), 4);
    const auto result = f.finish(Err::OPERATION_TIMEOUT);
    f.trace(Frames(highTrace.begin(), highTrace.begin() + expiry));
    const auto& plan = *result.program;
    CHECK(plan.unlockStatus && plan.unlockStatus->ok() && plan.lastPossibleWriteMs);
    CHECK(!plan.awaitingReload && !plan.completed && !plan.ambiguous);
    CHECK(plan.issued == (expiry >= 8 ? 4 : 0) && plan.failed == plan.issued);
    CHECK(plan.powerCycleRequired == (expiry >= 8));
    f.expireAt = 0;
    f.automatic = true;
    f.chip.advanceMs(7);
    CHECK(f.reset().status.is(Err::EEPROM_UNSAFE) && f.idle().ok());
    CHECK(f.reset().aggregateAck() == (expiry < 8));
  }

  for (const bool stuck : {false, true}) {
    Fixture f(model);
    f.start(highOnly(), 4, stuck ? 6 : 100);
    CHECK(f.step().inProgress() && f.step(5).inProgress());
    f.chip.words[4] = 0xC000;
    const auto status = f.step();
    f.chip.words[4] = 0x8000;
    if (!stuck) {
      CHECK(status.inProgress() && f.device.getOperationSnapshot().nextPollAtMs == 6);
      CHECK(f.device.poll(0, 1).inProgress() && f.bus.trace.size() == 7);
    }
    const auto result = f.finish(stuck ? Err::OPERATION_TIMEOUT : Err::OK);
    CHECK(result.program->powerCycleRequired == stuck && result.program->issued == (stuck ? 0 : 4));
    if (stuck) {
      f.automatic = true;
      CHECK(f.idle().ok() && f.reset().status.is(Err::EEPROM_UNSAFE));
    } else {
      auto frames = highTrace;
      frames.insert(frames.begin() + 6, std::vector<std::uint8_t>{4});
      f.trace(frames);
    }
  }
}

void latePublication(Model model) {
  Fixture f(model);
  f.expireAfterIdle = true;
  f.start(highOnly(), 4, 13);
  const auto result = f.finish(Err::OPERATION_TIMEOUT);
  f.trace(highTrace);
  CHECK(result.lastRead && result.lastRead->observedAtMs == 12);
  CHECK(result.program->completed == 4 && result.program->awaitingReload);
  CHECK(!result.program->powerCycleRequired && f.reset().aggregateAck());
}

void aliasConflict(Model model) {
  Fixture f(model);
  if (f.four) return;
  Device alias;
  CHECK(alias.bind(f.config).ok());
  Device* aliases[]{&alias, &f.device};
  f.start(highOnly(), 4);
  CHECK(f.step().inProgress() && f.step(5).inProgress());
  CHECK(f.device.cancel().is(Err::CANCELLED));
  CHECK(f.finish(Err::CANCELLED).program->original.identity.raw == 0x2117);
  f.chip.words[15] = 0x3117;
  CHECK(alias.probe().ok());
  f.automatic = true;
  const auto before = f.bus.trace.size();
  CHECK(f.device.verifyProgrammingIdle(aliases, 2).is(Err::IDENTITY_MISMATCH));
  CHECK(!OperationTestAccess::session(f.device)->awaitingReload && f.bus.trace.size() == before);
  CHECK(generalCallReset(f.config, aliases, 2).status.is(Err::EEPROM_UNSAFE));

  Fixture finished(model);
  CHECK(alias.bind(finished.config).ok());
  aliases[1] = &finished.device;
  finished.start(highOnly(), 4);
  CHECK(finished.finish(Err::OK).program->awaitingReload);
  finished.chip.words[15] = 0x3117;
  CHECK(alias.probe().ok());
  CHECK(generalCallReset(finished.config, aliases, 2).status.is(Err::IDENTITY_MISMATCH));
  CHECK(finished.bus.trace.size() == 10);
}

void reloadBinding(Model model) {
  Fixture f(model);
  f.start(highOnly(), 4);
  CHECK(f.finish(Err::OK).program->awaitingReload);
  FakeTmp11xDevice other(model);
  other.words[4] = 0x8000;
  CHECK(f.bus.attach(0x48, other));
  auto changed = f.config;
  changed.i2cAddress = 0x48;
  CHECK(f.device.bind(changed).ok());
  f.bus.trace.clear();
  ProgramVerification out;
  CHECK(f.device.verifyProgrammingReload(ProgramReload::SAME_UNIT_POWER_CYCLE, out).is(Err::INVALID_CONFIG));
  RegisterObservation lock;
  CHECK(f.device.readRegister(4, lock).is(Err::EEPROM_UNSAFE));
  CHECK(f.bus.trace.empty() && OperationTestAccess::session(f.device)->issued == 4);
  CHECK(f.device.bind(f.config).ok());
  f.chip.powerOn();
  f.automatic = true;
  CHECK(f.device.verifyProgrammingReload(ProgramReload::SAME_UNIT_POWER_CYCLE, out).ok());
  f.trace({{15}, {4}, {2}});
  CHECK(f.device.bind(changed).ok() && f.device.readRegister(4, lock).ok() && lock.raw == 0x8000);
  other.words[4] = 0;
  CHECK(f.device.recover().is(Err::EEPROM_UNSAFE));
}

void reloadBusy(Model model) {
  for (const bool stuck : {false, true}) {
    Fixture f(model);
    f.start(highOnly(), 4);
    CHECK(f.finish(Err::OK).program->awaitingReload);
    f.chip.reloadMs = stuck ? 100 : 9;
    f.chip.powerOn();
    f.bus.trace.clear();
    f.config.operationTimeoutMs = stuck ? 12 : 13;
    f.config.nowMs = [](void* user) {
      auto& f = *static_cast<Fixture*>(user);
      f.chip.advanceMs(1);
      return f.tick++;
    };
    CHECK(f.device.bind(f.config).ok());
    f.tick = 0;
    ProgramVerification out;
    const auto status = f.device.verifyProgrammingReload(ProgramReload::SAME_UNIT_POWER_CYCLE, out);
    CHECK(out.lock && out.lock->observedAtMs == 10 && out.lock->busy() == stuck);
    if (stuck) {
      f.trace({{15}, {4}, {4}});
      CHECK(status.is(Err::OPERATION_TIMEOUT) && out.failedPointer == 4 && !out.reloadedLocked);
      CHECK(OperationTestAccess::session(f.device)->awaitingReload && f.device.getSettingsSnapshot().eepromUnsafe);
    } else {
      f.trace({{15}, {4}, {4}, {2}});
      CHECK(status.ok() && out.reloadedLocked);
    }
  }
}

void reloadWords(Model model) {
  const struct {
    std::uint16_t config;
    std::uint16_t mismatched;
  } cases[] = {{0xE623, 0}, {0xE627, 0x186}, {0xEA23, 0x002}};
  for (const auto& [config, mismatched] : cases) {
    Fixture f(model);
    f.start(f.full(), 0x1EE);
    CHECK(f.finish(Err::OK, 32).program->completed == 0x1EE);
    CHECK(f.reset().aggregateAck());
    f.chip.words[1] |= 0xE003;  // Flags and nonpersistent low bits.
    if (mismatched == 0x186) {
      f.chip.words[1] ^= 0x0004;
      f.chip.words[2] ^= 0x8000;
      f.chip.words[7] ^= 1;
      f.chip.words[8] ^= 0x8000;
    } else if (mismatched == 0x002) {
      f.chip.words[1] = 0xEA23;  // MOD=10 is continuous, a valid mismatch against shutdown.
    }
    f.bus.trace.clear();
    f.automatic = true;
    f.tick = UINT32_MAX - 3;
    ProgramVerification out;
    CHECK(f.device.verifyProgrammingReload(ProgramReload::UNKNOWN, out).is(Err::INVALID_PARAM));
    CHECK(!out.reloadedLocked && out.session.issued == 0x1EE && f.bus.trace.empty());
    const auto status = f.device.verifyProgrammingReload(ProgramReload::SAME_UNIT_GENERAL_CALL, out);
    CHECK(status.is(mismatched ? Err::CONFIG_MISMATCH : Err::OK));
    f.trace({{15}, {4}, {1}, {2}, {3}, {5}, {6}, {7}, {8}});
    CHECK(out.reloadedLocked && !out.failedPointer && out.checked == 0x1EE);
    CHECK(out.mismatched == mismatched);
    CHECK(out.lock && out.lock->observedAtMs == 3 && !out.lock->busy() && !out.lock->unlocked());
    CHECK(out.words[1] == config && out.words[7] == (mismatched == 0x186 ? 0xFFFF : 0xFFFE));
    CHECK(f.device.getAlertStatus().readClearMask == 0xE000 && !(f.chip.words[1] & 0xE000));
    CHECK(!OperationTestAccess::session(f.device) && !f.device.getSettingsSnapshot().eepromUnsafe);
    CHECK(!f.device.isInitialized() && f.device.configTrust() == ConfigTrust::UNKNOWN);
    CHECK(f.device.verifyProgrammingReload(ProgramReload::SAME_UNIT_GENERAL_CALL, out)
              .is(Err::RESULT_NOT_AVAILABLE));
  }
}

void oneShotReload(Model model) {
  const struct {
    std::uint16_t config;
    bool late;
    Err status;
  } cases[] = {{0xEE23, false, Err::INVALID_CONFIG}, {0xEE27, false, Err::INVALID_CONFIG},
               {0xFE23, false, Err::MEASUREMENT_NOT_READY}, {0xEE23, true, Err::OPERATION_TIMEOUT}};
  for (const auto reload : {ProgramReload::SAME_UNIT_GENERAL_CALL, ProgramReload::SAME_UNIT_POWER_CYCLE}) {
    for (const auto& test : cases) {
      Fixture f(model);
      f.start(f.full(), 0x1EE);
      const auto plan = *f.finish(Err::OK, 32).program;
      if (reload == ProgramReload::SAME_UNIT_GENERAL_CALL) CHECK(f.reset().aggregateAck());
      else f.chip.powerOn();
      f.chip.words[1] = test.config;
      f.bus.trace.clear();
      f.automatic = true;
      if (test.late) f.expireAt = 3;
      ProgramVerification out;
      CHECK(f.device.verifyProgrammingReload(reload, out).is(test.status));
      f.trace({{15}, {4}, {1}});
      CHECK(!out.reloadedLocked && out.failedPointer == 1 && !out.checked && !out.mismatched);
      CHECK(out.session.issued == 0x1EE && out.session.lastPossibleWriteMs == plan.lastPossibleWriteMs);
      const auto& pending = OperationTestAccess::session(f.device);
      CHECK(pending && pending->issued == 0x1EE && pending->awaitingReload);
      CHECK(f.device.getSettingsSnapshot().eepromUnsafe && f.device.recover().is(Err::EEPROM_UNSAFE));
      const auto alerts = f.device.getAlertStatus();
      CHECK(alerts.pendingHigh && alerts.pendingLow && alerts.readClearMask == 0xE000);
      CHECK(alerts.lastConfigSource == ConfigReadSource::PROGRAM && !(f.chip.words[1] & 0xE000));
      CHECK(f.bus.trace.size() == 3);
    }
  }
}

void commissionThenAdopt(Model model) {
  Fixture f(model);
  ProgramRequest request;
  request.settings.mode = Mode::SHUTDOWN;
  request.settings.polarity = Polarity::ACTIVE_HIGH;
  request.settings.limits = {-256, 4992};
  request.fields = 7;  // CONFIG and both limits. Leave calibration and all data untouched.
  f.start(request, 0x0E);
  const auto result = f.finish(Err::OK);
  CHECK(result.program->issued == 0x0E && result.program->completed == 0x0E);
  f.trace({{15}, {4}, {1, 6, 0x20}, {1}, {4}, {4, 0x80, 0}, {4},
           {1, 6, 0x28}, {4}, {2, 0x13, 0x80}, {4}, {3, 0xFF, 0}, {4}});
  const auto cycles = f.chip.cycles;
  f.bus.trace.clear();
  f.automatic = true;
  f.chip.powerOn();
  ProgramVerification verified;
  CHECK(f.device.verifyProgrammingReload(ProgramReload::SAME_UNIT_POWER_CYCLE, verified).ok());
  CHECK(verified.reloadedLocked && verified.checked == 0x0E && !verified.mismatched);
  f.trace({{15}, {4}, {1}, {2}, {3}});
  CHECK(f.device.unbind().ok());

  // Later boots use a fresh driver and ordinary binding without commissioning hooks.
  f.config.i2cSessionWrite = nullptr;
  f.config.i2cScratchWrite = nullptr;
  f.config.i2cGeneralCall = nullptr;
  for (unsigned boot = 0; boot < 2; ++boot) {
    f.chip.powerOn();
    f.bus.trace.clear();
    Device fresh;
    CHECK(fresh.bind(f.config).ok());
    AdoptionEvidence evidence;
    CHECK(fresh.adopt(request.settings, evidence, ReloadEvidence::SAME_TARGET_UNCHANGED).ok());
    f.trace(f.four ? Frames{{15}, {4}, {1}, {2}, {3}} : Frames{{15}, {4}, {1}, {2}, {3}, {7}});
    CHECK(evidence.liveMatch && evidence.comparedDefaultsMatch);
    CHECK(fresh.isInitialized() && fresh.configTrust() == ConfigTrust::VERIFIED);
    const auto desired = fresh.getSettingsSnapshot().desired;
    CHECK(desired.mode == Mode::SHUTDOWN && desired.polarity == Polarity::ACTIVE_HIGH);
    CHECK(desired.limits.lowCounts == -256 && desired.limits.highCounts == 4992);
    CHECK(!desired.managedOffsetCounts && f.chip.words[7] == 0xFFFE);
    CHECK(f.four ? !evidence.offset : evidence.offset && evidence.offset->counts == -2);
    CHECK(f.chip.cycles == cycles);
  }
}

void ambiguousReload(Model model) {
  for (const bool applied : {false, true}) {
    Fixture f(model);
    ProgramRequest request;
    request.consent = TraceabilityLoss::ACKNOWLEDGE;
    request.data[f.four ? 3 : 2] = 0x1234;
    f.bus.script.resize(f.four ? 12 : 11);
    auto& fault = f.bus.script.back();
    fault.status = Status::Error(Err::I2C_TIMEOUT, "lost ACK at the final data word");
    if (applied) fault.failedWriteWord = 0x1234;
    f.start(request, 0x100);
    const auto result = f.finish(Err::I2C_TIMEOUT);
    CHECK(result.program->ambiguous == 0x100 && result.program->powerCycleRequired);
    f.chip.advanceMs(7);
    f.chip.powerOn();
    CHECK(f.device.unbind().ok() && f.device.bind(f.config).ok());
    f.automatic = true;
    f.bus.trace.clear();
    ProgramVerification out;
    CHECK(f.device.verifyProgrammingReload(ProgramReload::SAME_UNIT_GENERAL_CALL, out).is(Err::EEPROM_UNSAFE));
    CHECK(f.bus.trace.empty());
    const auto status = f.device.verifyProgrammingReload(ProgramReload::SAME_UNIT_POWER_CYCLE, out);
    f.trace({{15}, {4}, {8}});
    CHECK(status.is(applied ? Err::OK : Err::CONFIG_MISMATCH));
    CHECK(out.session.issued == 0x100 && out.session.ambiguous == 0x100 && out.session.failed == 0x100);
    CHECK(out.session.lastPossibleWriteMs == result.program->lastPossibleWriteMs);
    CHECK(out.reloadedLocked && out.checked == 0x100 && out.mismatched == (applied ? 0 : 0x100));
    CHECK(out.words[8] == (applied ? 0x1234 : 0xABCD));
    CHECK(f.chip.cycles[8] == (applied ? 1u : 0u));
  }
}

void incompleteReload(Model model) {
  const Frames reads{{15}, {4}, {1}, {2}, {3}, {5}, {6}, {7}, {8}};
  for (const bool late : {false, true}) {
    for (std::size_t n = 1; n <= reads.size(); ++n) {
      Fixture f(model);
      f.start(f.full(), 0x1EE);
      CHECK(f.finish(Err::OK, 32).program->awaitingReload);
      f.chip.powerOn();
      f.chip.words[1] |= 0xE000;
      f.bus.trace.clear();
      f.automatic = true;
      if (late) f.expireAt = n;
      else {
        f.bus.script.resize(n);
        f.bus.script.back().receivedBytes = 1;
      }
      ProgramVerification out;
      const auto status = f.device.verifyProgrammingReload(ProgramReload::SAME_UNIT_POWER_CYCLE, out);
      CHECK(status.is(late ? Err::OPERATION_TIMEOUT : Err::I2C_SHORT_TRANSFER));
      f.trace(Frames(reads.begin(), reads.begin() + n));
      CHECK(!out.reloadedLocked && out.failedPointer == reads[n - 1][0]);
      CHECK(!(out.checked & (1u << *out.failedPointer)) && out.session.issued == 0x1EE);
      CHECK(OperationTestAccess::session(f.device)->awaitingReload && f.device.getSettingsSnapshot().eepromUnsafe);
      CHECK(f.device.recover().is(Err::EEPROM_UNSAFE) && f.bus.trace.size() == n);
      if (n == 3 && late) CHECK(f.device.getAlertStatus().pendingHigh && f.device.getAlertStatus().pendingLow);
      f.expireAt = 0;
      f.bus.trace.clear();
      CHECK(f.device.verifyProgrammingReload(ProgramReload::SAME_UNIT_POWER_CYCLE, out).ok());
      f.trace(reads);
    }
  }

  for (const auto pointer : {15, 4, 1}) {
    Fixture f(model);
    f.start(f.full(), 0x1EE);
    CHECK(f.finish(Err::OK, 32).program->awaitingReload);
    f.chip.powerOn();
    f.bus.trace.clear();
    f.automatic = true;
    if (pointer == 15) f.chip.words[15] = f.four ? 0x2117 : 0x3117;
    else if (pointer == 4) f.chip.words[4] = 0x8000;
    else f.chip.words[1] |= 0x1000;
    ProgramVerification out;
    const auto status = f.device.verifyProgrammingReload(ProgramReload::SAME_UNIT_POWER_CYCLE, out);
    CHECK(status.is(pointer == 15 ? Err::IDENTITY_MISMATCH :
                    pointer == 4 ? Err::EEPROM_UNSAFE : Err::MEASUREMENT_NOT_READY));
    CHECK(out.failedPointer == pointer && !out.checked && !out.reloadedLocked);
    CHECK(OperationTestAccess::session(f.device)->issued == 0x1EE);
    CHECK(f.bus.trace.size() == (pointer == 15 ? 1u : pointer == 4 ? 2u : 3u));
  }
}

void interruptedPower(Model model) {
  using Outcome = FakeTmp11xDevice::InterruptedWord;
  auto frames = fullPreflight(model);
  frames.push_back({4, 0x80, 0});
  const auto unlock = frames.size();
  frames.push_back({4});
  const auto ready = frames.size();
  // A 9 ms scenario gives one BUSY observation and one idle observation per write.
  for (const auto& write : fullWrites) frames.insert(frames.end(), {write, {4}, {4}});

  for (std::size_t cut = 0; cut <= frames.size(); ++cut) {
    const auto progress = cut > ready ? cut - ready : 0;
    Frames reads{{15}, {4}};
    unsigned issued = 0;
    unsigned completed = 0;
    for (std::size_t i = 0; i * 3 < progress; ++i) {
      const auto pointer = fullWrites[i][0];
      reads.push_back({pointer});
      issued |= 1u << pointer;
      if ((i + 1) * 3 <= progress) completed = issued;
    }
    const auto interrupted = issued & ~completed;
    const bool terminal = cut == frames.size();
    for (const bool eun : {false, true}) {
      for (const auto outcome : {Outcome::OLD, Outcome::NEW, Outcome::UNKNOWN}) {
        if (!interrupted && outcome != Outcome::OLD) continue;
        Fixture f(model);
        f.chip.programMs = 9;
        // Make the previous cell distinguishable even for CONFIG and zero data.
        for (const auto& write : fullWrites) f.chip.generalCallImage->at(write[0]) ^= 4;
        f.chip.powerOn();
        f.start(f.full(), 0x1EE);
        std::optional<std::uint32_t> lastWrite;
        for (std::size_t i = 0; i < cut; ++i) {
          f.step();
          CHECK(f.bus.trace.size() == i + 1);
          if (i + 1 >= unlock && frames[i].size() == 3) lastWrite = f.tick;
          if (i >= ready && frames[i].size() == 1) {
            const bool busy = (i - ready) % 3 == 1;
            CHECK(f.bus.trace.back().rx.at(0) == (busy ? 0xC0 : 0x80));
          }
        }
        f.chip.interruptPower(outcome, eun, 0x0554);
        CHECK(f.chip.unknownCells == (outcome == Outcome::UNKNOWN ? interrupted : 0));
        CHECK(f.device.resultPending() == terminal);
        // The owner reports interference before permitting another poll.
        if (!terminal) CHECK(f.device.cancel().is(Err::CANCELLED));
        const auto result = f.finish(terminal ? Err::OK : Err::CANCELLED);
        CHECK(f.device.invalidateDeviceState().ok());
        f.trace(Frames(frames.begin(), frames.begin() + cut));
        const auto& plan = *result.program;
        CHECK(plan.issued == issued && plan.completed == completed && plan.failed == interrupted);
        CHECK(!plan.ambiguous && plan.awaitingReload == terminal);
        CHECK(plan.lastPossibleWriteMs == lastWrite);
        for (const auto& write : fullWrites) CHECK(f.chip.cycles[write[0]] == ((issued >> write[0]) & 1u));

        f.bus.trace.clear();
        f.automatic = true;
        ProgramVerification out;
        if (cut < unlock) {
          CHECK(f.device.verifyProgrammingReload(ProgramReload::UNKNOWN, out).is(Err::RESULT_NOT_AVAILABLE));
        } else {
          CHECK(f.reset().status.is(Err::EEPROM_UNSAFE));
          CHECK(f.device.recover().is(Err::EEPROM_UNSAFE));
          CHECK(f.device.verifyProgrammingReload(ProgramReload::UNKNOWN, out).is(Err::INVALID_PARAM));
          if (!terminal) {
            CHECK(f.device.verifyProgrammingReload(ProgramReload::SAME_UNIT_GENERAL_CALL, out)
                      .is(Err::EEPROM_UNSAFE));
          }
        }
        CHECK(f.bus.trace.empty());
        Device* aliases[]{&f.device};
        CHECK(verifyGeneralCallIdle(aliases, 1).ok());
        f.trace({{4}});
        CHECK(f.bus.trace.front().rx.at(0) == (eun ? 0x80 : 0));
        CHECK(f.device.getSettingsSnapshot().eepromUnsafe == (eun || cut >= unlock));
        if (cut < unlock) continue;
        if (!terminal) CHECK(f.reset().status.is(Err::EEPROM_UNSAFE));
        const auto& saved = OperationTestAccess::session(f.device);
        CHECK(f.bus.trace.size() == 1 && saved && saved->awaitingReload == terminal);

        // Neither the supply disturbance nor a clear BUSY bit proves a reload.
        f.chip.powerOn();
        f.bus.trace.clear();
        const auto status = f.device.verifyProgrammingReload(ProgramReload::SAME_UNIT_POWER_CYCLE, out);
        f.trace(reads);
        const auto mismatch = outcome == Outcome::NEW ? 0 : interrupted;
        CHECK(status.is(mismatch ? Err::CONFIG_MISMATCH : Err::OK));
        CHECK(out.reloadedLocked && out.checked == issued && out.mismatched == mismatch);
        CHECK(out.session.issued == issued && out.session.completed == completed);
        CHECK(out.session.failed == interrupted && !out.session.ambiguous);
        CHECK(out.session.lastPossibleWriteMs == lastWrite);
        if (interrupted) {
          const auto p = reads.back()[0];
          const auto expected = outcome == Outcome::UNKNOWN ? 0x0554
                                                            : plan.words[p] ^ (outcome == Outcome::OLD ? 4 : 0);
          CHECK(out.words[p] == expected);
        }
      }
    }
  }
}

void restartedOwner(Model model) {
  for (const auto outcome : {Err::OK, Err::CANCELLED, Err::I2C_TIMEOUT, Err::OPERATION_TIMEOUT}) {
    Fixture f(model);
    f.tick = 10000;
    const bool ambiguous = outcome == Err::I2C_TIMEOUT;
    const bool timedOut = outcome == Err::OPERATION_TIMEOUT;
    if (ambiguous) {
      f.bus.script.resize(f.four ? 24 : 23);
      auto& last = f.bus.script.back();
      last.status = Status::Error(Err::I2C_TIMEOUT, "lost ACK for data at 08");
      last.failedWriteWord = 0xABCD;
    }
    if (timedOut) f.chip.programMs = 11;
    if (timedOut || outcome == Err::CANCELLED) f.start(highOnly(), 4, 16);
    else f.start(f.full(), 0x1EE);
    const auto checkOccupied = [&] {
      const auto frames = f.bus.trace.size();
      Device* aliases[]{&f.device};
      ProgramVerification blocked;
      blocked.reloadedLocked = true;
      blocked.checked = 4;
      CHECK(f.device.restoreProgrammingSession(ProgramHistory::UNKNOWN, {}).is(Err::BUSY));
      CHECK(f.device.verifyProgrammingIdle(aliases, 1).is(Err::BUSY));
      CHECK(f.device.verifyProgrammingReload(ProgramReload::SAME_UNIT_POWER_CYCLE, blocked).is(Err::BUSY));
      CHECK(!blocked.reloadedLocked && !blocked.checked && f.bus.trace.size() == frames);
    };
    checkOccupied();
    if (outcome == Err::CANCELLED) {
      CHECK(f.step().inProgress() && f.step(7).inProgress());
      CHECK(f.device.cancel().is(Err::CANCELLED));
      CHECK(f.device.resultPending());
      checkOccupied();
    }
    auto history = *f.finish(outcome, 32).program;
    CHECK(history.lastPossibleWriteMs && *history.lastPossibleWriteMs >= 10000);
    if (outcome != Err::OK) history.lastPossibleWriteMs.reset();
    CHECK(f.device.unbind().ok());
    f.bus.trace.clear();
    f.tick = UINT32_MAX - 3;
    f.automatic = true;
    const auto cycles = f.chip.cycles;

    Device fresh;
    Device* list[]{&fresh};
    CHECK(fresh.bind(f.config).ok() && fresh.invalidateDeviceState().ok());
    CHECK(fresh.restoreProgrammingSession(ProgramHistory::SAME_UNIT_COMPLETE, history).ok());
    const auto& saved = OperationTestAccess::session(fresh);
    CHECK(saved && !saved->awaitingReload && saved->issued == history.issued);
    CHECK(!fresh.identityInfo().rawValid && !fresh.getSettingsSnapshot().startupReady);
    CHECK(fresh.getSettingsSnapshot().eepromUnsafe && fresh.recover().is(Err::EEPROM_UNSAFE));
    CHECK(generalCallReset(f.config, list, 1).status.is(Err::EEPROM_UNSAFE));
    ProgramVerification out;
    CHECK(fresh.verifyProgrammingReload(ProgramReload::SAME_UNIT_GENERAL_CALL, out).is(Err::EEPROM_UNSAFE));
    CHECK(f.bus.trace.empty());
    if (history.failed) {
      const auto first = f.tick;
      CHECK(fresh.verifyProgrammingIdle(list, 1).is(Err::MEASUREMENT_NOT_READY));
      CHECK(f.tick - first == 10);
      CHECK(!saved->awaitingReload && generalCallReset(f.config, list, 1).status.is(Err::EEPROM_UNSAFE));
      f.trace({{4}});
      f.bus.trace.clear();
      f.chip.advanceMs(20);
    }
    const auto start = f.tick;
    CHECK(fresh.verifyProgrammingIdle(list, 1).ok() && saved->awaitingReload);
    CHECK(f.tick - start == 10);  // Start, eight ticks to dispatch and the transfer stamp.
    f.trace({{4}});
    f.bus.trace.clear();
    const auto reset = generalCallReset(f.config, list, 1);
    if (ambiguous || timedOut) {
      CHECK(reset.status.is(Err::EEPROM_UNSAFE) && !reset.attempted());
      CHECK(fresh.verifyProgrammingReload(ProgramReload::SAME_UNIT_GENERAL_CALL, out).is(Err::EEPROM_UNSAFE));
      CHECK(f.bus.trace.empty());
      f.chip.powerOn();
    } else {
      CHECK(reset.aggregateAck() && f.bus.trace.size() == 1 && f.bus.trace[0].address == 0);
      CHECK(f.bus.trace[0].tx == std::vector<std::uint8_t>{6});
      f.bus.trace.clear();
    }
    CHECK(fresh.verifyProgrammingReload(ProgramReload::UNKNOWN, out).is(Err::INVALID_PARAM));
    CHECK(!out.reloadedLocked && fresh.getSettingsSnapshot().eepromUnsafe && f.bus.trace.empty());
    // The scenario now supplies a separate witness of reload on this unit.
    const auto witness = ambiguous || timedOut ? ProgramReload::SAME_UNIT_POWER_CYCLE
                                               : ProgramReload::SAME_UNIT_GENERAL_CALL;
    CHECK(fresh.verifyProgrammingReload(witness, out).ok() && out.reloadedLocked);
    if (timedOut || outcome == Err::CANCELLED) f.trace({{15}, {4}, {2}});
    else f.trace({{15}, {4}, {1}, {2}, {3}, {5}, {6}, {7}, {8}});
    CHECK(out.checked == history.issued && out.session.issued == history.issued && f.chip.cycles == cycles);
    CHECK(out.session.completed == history.completed && out.session.failed == history.failed);
    CHECK(out.session.ambiguous == (ambiguous ? 0x100 : 0));
    CHECK(out.session.lastPossibleWriteMs == history.lastPossibleWriteMs);
    CHECK(!fresh.getSettingsSnapshot().eepromUnsafe && !fresh.isInitialized());
  }
}

void restartDuringWrite(Model model) {
  Fixture f(model);
  CHECK(f.device.unbind().ok());
  f.automatic = false;
  ProgramPlan history;
  {
    Device prior;
    CHECK(prior.bind(f.config).ok());
    f.chip.armSession(4);
    CHECK(prior.startProgram(highOnly(), UINT32_MAX, 100, f.token).inProgress());
    CHECK(prior.poll(0, 1).inProgress());
    f.tick = 4;
    CHECK(prior.poll(0, 6).inProgress());
    f.trace(Frames(highTrace.begin(), highTrace.begin() + 7));
    CHECK(f.bus.trace[1].rx == std::vector<std::uint8_t>({0, 0}));
    // The owner records the possible dispatch before allowing it. A reboot
    // loses the callback outcome, the device instance and the clock epoch.
    history.original.identity = prior.identityInfo();
    history.original.lock = EepromLockObservation{0, f.tick};
    history.unlockStatus = f.bus.trace[5].result;
    history.words[2] = 0x1200;
    history.selected = history.issued = history.failed = history.ambiguous = 4;
    history.powerCycleRequired = true;
    CHECK(prior.poll(0, 1).inProgress());
  }
  f.trace(Frames(highTrace.begin(), highTrace.begin() + 8));
  f.bus.trace.clear();
  f.automatic = true;
  f.tick = 0;
  CHECK(f.device.bind(f.config).ok() && f.device.invalidateDeviceState().ok());
  CHECK(f.device.restoreProgrammingSession(ProgramHistory::SAME_UNIT_COMPLETE, history).ok());
  CHECK(f.reset().status.is(Err::EEPROM_UNSAFE) && f.bus.trace.empty());
  f.chip.advanceMs(7);
  CHECK(f.idle().ok() && f.reset().status.is(Err::EEPROM_UNSAFE));
  f.trace({{4}});
  f.chip.powerOn();
  f.bus.trace.clear();
  ProgramVerification out;
  CHECK(f.device.verifyProgrammingReload(ProgramReload::SAME_UNIT_POWER_CYCLE, out).ok());
  f.trace({{15}, {4}, {2}});
  CHECK(out.reloadedLocked && out.checked == 4 && !out.mismatched && f.chip.cycles[2] == 1);
  CHECK(out.session.issued == 4 && out.session.ambiguous == 4 && !out.session.completed);
}

void restoredSkips(Model model) {
  Fixture f(model);
  f.image();
  auto request = f.full();
  request.data[1] = 1;
  f.start(request, 0x40);
  const auto history = *f.finish(Err::OK, 32).program;
  CHECK(history.issued == 0x40 && history.skipped == 0x1AE);
  CHECK(f.device.unbind().ok());
  f.bus.trace.clear();
  f.automatic = true;
  Device fresh;
  CHECK(fresh.bind(f.config).ok());
  for (std::size_t i = 0; i < history.original.wordCount; ++i) {
    auto bad = history;
    bad.words[history.original.words[i].pointer] ^= 1;
    CHECK(fresh.restoreProgrammingSession(ProgramHistory::SAME_UNIT_COMPLETE, bad).is(Err::EEPROM_UNSAFE));
  }
  CHECK(fresh.restoreProgrammingSession(ProgramHistory::SAME_UNIT_COMPLETE, history).ok());
  CHECK(f.bus.trace.empty());
  f.chip.powerOn();
  ProgramVerification out;
  CHECK(fresh.verifyProgrammingReload(ProgramReload::SAME_UNIT_POWER_CYCLE, out).ok());
  CHECK(out.checked == 0x40 && out.session.skipped == 0x1AE);
  f.trace({{15}, {4}, {6}});
}

void missingHistory(Model model) {
  Fixture f(model);
  f.start(f.full(), 0x1EE);
  const auto history = *f.finish(Err::OK, 32).program;
  f.chip.powerOn();
  f.automatic = true;
  f.bus.trace.clear();
  Device fresh;
  Device* list[]{&fresh};
  CHECK(fresh.restoreProgrammingSession(ProgramHistory::UNKNOWN, {}).is(Err::NOT_BOUND));
  CHECK(fresh.bind(f.config).ok() && fresh.invalidateDeviceState().ok());
  CHECK(fresh.restoreProgrammingSession(ProgramHistory::UNKNOWN, history).is(Err::EEPROM_UNSAFE));
  CHECK(fresh.unbind().ok() && fresh.bind(f.config).ok() && fresh.invalidateDeviceState().ok());
  const auto restore = [&](const ProgramPlan& record) {
    return fresh.restoreProgrammingSession(ProgramHistory::SAME_UNIT_COMPLETE, record);
  };
  CHECK(restore({}).is(Err::EEPROM_UNSAFE));
  if (!f.four) {
    auto replaced = history;
    replaced.original.identity.raw = 0x3117;  // Saved revision still says 2.
    CHECK(restore(replaced).is(Err::EEPROM_UNSAFE));
  }
  auto interrupted = history;
  interrupted.issued = interrupted.completed = 0;
  interrupted.awaitingReload = false;
  for (const auto code : {Err::INVALID_CONFIG, Err::IN_PROGRESS, Err::I2C_NOT_STARTED, static_cast<Err>(255)}) {
    interrupted.unlockStatus = Status::Error(code, "impossible attempted unlock");
    CHECK(restore(interrupted).is(Err::EEPROM_UNSAFE));
  }
  for (const auto code : {Err::I2C_TIMEOUT, Err::I2C_ERROR}) {
    Device restarted;
    CHECK(restarted.bind(f.config).ok() && restarted.invalidateDeviceState().ok());
    interrupted.unlockStatus = Status::Error(code, "possible unlock");
    CHECK(restarted.restoreProgrammingSession(ProgramHistory::SAME_UNIT_COMPLETE, interrupted).ok());
  }
  for (unsigned fault = 0; fault < 15; ++fault) {
    auto bad = history;
    switch (fault) {
      case 0: bad.original.identity.i2cAddress = 0x48; break;
      case 1: bad.original.identity.model = model == Model::TMP117 ? Model::TMP119 : Model::TMP117; break;
      case 2: bad.original.identity.raw = 0; break;
      case 3: bad.original.wordCount = 255; break;
      case 4: bad.unlockStatus.reset(); break;
      case 5: bad.selected |= 0x10; break;
      case 6: bad.skipped = 4; break;
      case 7: bad.issued = bad.completed = 0x100; break;
      case 8: bad.ambiguous = bad.failed = 0x100; bad.completed &= ~0x100; break;
      case 9: bad.words[1] = 0; break;
      case 10: bad.words[1] |= 2; break;
      case 11: bad.original.identity.group = IdentityGroup::UNKNOWN; break;
      case 12: bad.original.identity.revisionValid = !history.original.identity.revisionValid; break;
      case 13: bad.original.identity.revision ^= 1; break;
      case 14: bad.words[1] |= 0x10; bad.words[2] = 0xFDFF; break;
    }
    CHECK(restore(bad).is(Err::EEPROM_UNSAFE));
  }
  ProgramVerification out;
  CHECK(fresh.verifyProgrammingReload(ProgramReload::SAME_UNIT_POWER_CYCLE, out).is(Err::EEPROM_UNSAFE));
  CHECK(fresh.verifyProgrammingIdle(list, 1).is(Err::EEPROM_UNSAFE));
  CHECK(fresh.startProgram(highOnly(), UINT32_MAX, 100, f.token).is(Err::EEPROM_UNSAFE));
  CHECK(fresh.recover().is(Err::EEPROM_UNSAFE) && f.bus.trace.empty());
  CHECK(verifyGeneralCallIdle(list, 1).ok());
  CHECK(generalCallReset(f.config, list, 1).status.is(Err::EEPROM_UNSAFE));
  CHECK(restore(history).ok());
  CHECK(fresh.restoreProgrammingSession(ProgramHistory::UNKNOWN, {}).is(Err::EEPROM_UNSAFE));
  CHECK(generalCallReset(f.config, list, 1).status.is(Err::EEPROM_UNSAFE));
  f.trace({{4}});
  f.bus.trace.clear();
  CHECK(fresh.verifyProgrammingReload(ProgramReload::SAME_UNIT_POWER_CYCLE, out).ok());
  CHECK(out.checked == 0x1EE && !out.mismatched);
  f.trace({{15}, {4}, {1}, {2}, {3}, {5}, {6}, {7}, {8}});
}

void tokenBoundary(Model model) {
  using detail::WritePurpose;
  Fixture f(model);
  f.start(highOnly(), 4);
  CHECK(f.step().inProgress() && f.step(4).inProgress());
  const auto transport = detail::RegisterTransport::tracked(f.device);
  const auto denied = [&](WritePurpose purpose, OperationToken token, std::uint8_t p, std::uint16_t value) {
    const auto count = f.bus.trace.size();
    const auto write = detail::writeWord(transport, p, value, {purpose, true, true, token}, 50);
    CHECK(!write.attempted && write.status.is(Err::EEPROM_UNSAFE) && f.bus.trace.size() == count);
  };
  denied(WritePurpose::SESSION_UNLOCK, f.token, 4, 0x8000);
  CHECK(f.step(2).inProgress());
  denied(WritePurpose::SESSION_PROGRAM, f.token, 2, 0x1200);
  OperationTestAccess::grantTransfer(f.device, true);
  denied(WritePurpose::LIMIT, {}, 2, 0x1200);
  denied(WritePurpose::LOCKED_SCRATCH, {}, 5, 0x1234);
  denied(WritePurpose::SESSION_PROGRAM, {}, 2, 0x1200);
  denied(WritePurpose::SESSION_PROGRAM, {&f.device, f.token.serial + 1}, 2, 0x1200);
  denied(WritePurpose::SESSION_PROGRAM, f.token, 3, 0x1200);
  denied(WritePurpose::SESSION_PROGRAM, f.token, 2, 0x1201);
  denied(WritePurpose::SESSION_UNLOCK, f.token, 4, 0x8000);
  OperationTestAccess::grantTransfer(f.device, false);
  CHECK(f.finish(Err::OK).program->completed == 4);
  denied(WritePurpose::SESSION_PROGRAM, f.token, 2, 0x1200);
  f.trace(highTrace);
}

}  // namespace

int main() {
  for (auto model : {Model::TMP116, Model::TMP116N, Model::TMP117, Model::TMP117M, Model::TMP117N, Model::TMP119}) {
    admission(model);
    synchronousProgramming(model);
    plans(model);
    continuity(model);
    oneShotImage(model);
    shutdownBoundary(model);
    busyVerification(model);
    partialThermDefaults(model);
    interruptedGuards(model);
    startupAndFaults(model);
    interruptedUnlock(model);
    writeFailures(model);
    busyAndLoss(model);
    sessionDeadlines(model);
    latePublication(model);
    reloadBusy(model);
    reloadBinding(model);
    reloadWords(model);
    oneShotReload(model);
    commissionThenAdopt(model);
    ambiguousReload(model);
    incompleteReload(model);
    interruptedPower(model);
    restartedOwner(model);
    restartDuringWrite(model);
    restoredSkips(model);
    missingHistory(model);
    tokenBoundary(model);
    aliasConflict(model);
  }
}
