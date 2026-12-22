#include "TMP11x/TMP11x.h"
#include "support/FakeTmp11xDevice.h"

#include <cstdio>
#include <cstdlib>
#include <functional>
#include <string>
#include <vector>

namespace {

using namespace ::TMP11x;
using namespace ::TMP11x::test;
using Device = ::TMP11x::TMP11x;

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
  std::uint32_t tick = 0;
  bool ticking = false;
  bool hasOffset;
  std::function<void()> onClock;

  explicit Fixture(Model model = Model::TMP117)
      : chip(model), hasOffset(model != Model::TMP116 && model != Model::TMP116N) {
    config.model = model;
    config.i2cAddress = 0x49;
    config.i2cWrite = FakeTmp11xBus::write;
    config.i2cWriteRead = FakeTmp11xBus::writeRead;
    config.i2cUser = &bus;
    config.timeUser = this;
    config.nowMs = [](void* user) {
      auto& f = *static_cast<Fixture*>(user);
      if (f.onClock) f.onClock();
      const auto now = f.tick;
      if (f.ticking) f.tick += f.config.clockResolutionMs;
      return now;
    };
    config.settings.limits = {-512, -384};
    chip.words[15] = hasOffset ? 0x2117 : 0x1116;
    chip.words[7] = 0x1234;
    chip.words[3] = 0xFE00;
    chip.words[2] = 0xFE80;
    CHECK(bus.attach(config.i2cAddress, chip));
  }

  void begin() {
    ticking = true;
    CHECK(device.begin(config).ok());
    ticking = false;
    bus.trace.clear();
  }

  Status poll(std::uint8_t allowance) {
    const auto before = bus.trace.size();
    auto status = device.poll(0x88888888, allowance);
    CHECK(bus.trace.size() - before <= allowance);
    CHECK(bus.trace.size() - before <= 32);
    return status;
  }

  Status finish(std::uint8_t allowance = 255) {
    for (unsigned turn = 0; turn < 300; ++turn) {
      auto status = poll(allowance);
      if (!status.inProgress()) return status;
      tick += config.clockResolutionMs;
    }
    CHECK(false);
    return {};
  }

  void pendingThrough(std::size_t count) {
    for (unsigned turn = 0; bus.trace.size() < count && turn < 256; ++turn) {
      CHECK(poll(1).inProgress());
      tick += config.clockResolutionMs;
    }
    CHECK(bus.trace.size() == count);
  }

  OperationResult take(Err expected, OperationKind kind) {
    const auto count = bus.trace.size();
    CHECK(poll(255).is(expected));
    OperationResult result;
    CHECK(device.takeResult(token, result).ok());
    CHECK(result.kind == kind && result.status.is(expected) && result.token == token);
    CHECK(!result.sample && !result.readKind && count == bus.trace.size());
    CHECK(result.callbackCount == count);
    return result;
  }
};

Config thermTarget(const Fixture& f) {
  auto c = f.config;
  c.settings.mode = Mode::SHUTDOWN;
  c.settings.cycle = Cycle::CODE_3;
  c.settings.averaging = Averaging::SAMPLES_32;
  c.settings.alertMode = AlertMode::THERM;
  c.settings.polarity = Polarity::ACTIVE_HIGH;
  c.settings.pinFunction = PinFunction::DATA_READY;
  c.settings.limits = {-256, 384};
  if (f.hasOffset) c.settings.managedOffsetCounts = -32;
  return c;
}

Config alertTarget(const Fixture& f) {
  auto c = f.config;
  c.settings.limits = {-512, -1024};  // Deliberately inverted alert window.
  return c;
}

void sameSettings(const SensorSettings& a, const SensorSettings& b) {
  CHECK(a.mode == b.mode && a.cycle == b.cycle && a.averaging == b.averaging);
  CHECK(a.alertMode == b.alertMode && a.polarity == b.polarity && a.pinFunction == b.pinFunction);
  CHECK(a.limits.lowCounts == b.limits.lowCounts && a.limits.highCounts == b.limits.highCounts);
  CHECK(a.managedOffsetCounts == b.managedOffsetCounts);
}

std::string transcript(const Fixture& f) {
  std::string result;
  for (const auto& frame : f.bus.trace) {
    CHECK(frame.address == 0x49);
    char token[16];
    if (frame.combinedRead) {
      CHECK(frame.tx.size() == 1 && frame.rxLen == 2);
      std::snprintf(token, sizeof(token), "R%02X", unsigned(frame.tx[0]));
    } else {
      CHECK(frame.tx.size() == 3 && frame.rxLen == 0);
      std::snprintf(token, sizeof(token), "W%02X=%02X%02X", unsigned(frame.tx[0]),
                    unsigned(frame.tx[1]), unsigned(frame.tx[2]));
    }
    if (!result.empty()) result += ' ';
    result += token;
  }
  return result;
}

std::string initialTrace(bool offset, bool busy = false) {
  return std::string(busy ? "R0F R04 R04 R01 " : "R0F ") +
         "R04 R01 R03 R02 W01=0620 R01 W03=FE00 R03 W02=FE80 R02" +
         (offset ? " R07" : "") + " R01 W01=0220 R01";
}

std::string configureTrace(bool therm, bool offset, OperationKind kind = OperationKind::CONFIGURE,
                           bool renewGuard = false) {
  const auto current = std::string("R0F R04 R01") + (renewGuard ? " R04 R01" : "") + " R03 R02";
  if (therm) {
    return current + " W01=05CC R01 W02=0180 R02 W03=FF00 R03" +
           (offset ? " W07=FFE0 R07" : "") + " W01=05DC R01 W01=05DC R01";
  }
  return current + (offset && kind == OperationKind::CONFIGURE ? " R07" : "") +
         " W01=0620 R01 W03=FE00 R03 W02=FC00 R02" + (offset ? " R07" : "") + " R01 W01=0220 R01";
}

void crossedLimitTransitions() {
  for (const auto model : {Model::TMP116, Model::TMP116N, Model::TMP117, Model::TMP117M,
                           Model::TMP117N, Model::TMP119}) {
    Fixture f(model);
    const auto crossed = alertTarget(f);
    const auto ordered = thermTarget(f);
    f.chip.words[1] = 0x0220;
    f.chip.words[2] = 0xFC00;
    f.chip.words[3] = 0xFE00;
    CHECK(f.device.bind(f.config).ok());
    CHECK(f.device.startAdopt(crossed.settings, 0, 1000, f.token).inProgress());
    CHECK(f.finish(1).ok());
    CHECK(!f.take(Err::OK, OperationKind::ADOPT).writePossible);
    CHECK(transcript(f) == (f.hasOffset ? "R0F R04 R01 R02 R03 R07" : "R0F R04 R01 R02 R03"));
    f.bus.trace.clear();
    auto invalid = crossed;
    invalid.settings.alertMode = AlertMode::THERM;
    CHECK(f.device.setAlert(AlertMode::THERM, Polarity::ACTIVE_LOW, PinFunction::THRESHOLD).is(Err::INVALID_CONFIG));
    CHECK(f.device.startConfigure(invalid, 0, 1000, f.token).is(Err::INVALID_CONFIG));
    CHECK(f.bus.trace.empty() && f.device.configTrust() == ConfigTrust::VERIFIED);
    sameSettings(f.device.desiredSettings(), crossed.settings);

    // ACK without changing TLOW. Even though the new THIGH now exceeds
    // the old TLOW, the requested pair has not been verified.
    f.bus.script.resize(10);
    f.bus.script.back().ignoreSuccessfulWrite = true;
    CHECK(f.device.startConfigure(ordered, 0, 1000, f.token).inProgress());
    CHECK(f.finish(1).is(Err::CONFIG_MISMATCH));
    CHECK(f.take(Err::CONFIG_MISMATCH, OperationKind::CONFIGURE).writePossible);
    CHECK(transcript(f) == "R0F R04 R01 R03 R02 W01=05CC R01 W02=0180 R02 W03=FF00 R03");
    CHECK(f.chip.words[1] == 0x05CC && f.device.configTrust() == ConfigTrust::DIRTY);
    sameSettings(f.device.desiredSettings(), ordered.settings);

    // Recovery may encounter a crossed pair with THERM already active.
    f.chip.words[1] = 0x0230;
    f.chip.words[2] = 0xFC00;
    f.bus.trace.clear();
    CHECK(f.device.startRecover(0, 1000, f.token).inProgress());
    CHECK(f.finish(1).ok());
    CHECK(f.take(Err::OK, OperationKind::RECOVER).writePossible);
    CHECK(transcript(f) == configureTrace(true, f.hasOffset, OperationKind::RECOVER));
    CHECK(f.device.configTrust() == ConfigTrust::VERIFIED && f.chip.words[1] == 0x05DC);

    // If alert mode did not take effect, neither threshold may change.
    f.bus.trace.clear();
    f.bus.script.resize(f.hasOffset ? 7 : 6);
    f.bus.script.back().ignoreSuccessfulWrite = true;
    CHECK(f.device.startConfigure(crossed, 0, 1000, f.token).inProgress());
    CHECK(f.finish(1).is(Err::CONFIG_MISMATCH));
    CHECK(f.take(Err::CONFIG_MISMATCH, OperationKind::CONFIGURE).writePossible);
    CHECK(transcript(f) == (f.hasOffset ? "R0F R04 R01 R03 R02 R07 W01=0620 R01"
                                       : "R0F R04 R01 R03 R02 W01=0620 R01"));
    CHECK(f.device.configTrust() == ConfigTrust::DIRTY && f.chip.words[1] == 0x05DC);
    sameSettings(f.device.desiredSettings(), crossed.settings);
    f.bus.trace.clear();
    CHECK(f.device.startRecover(0, 1000, f.token).inProgress());
    CHECK(f.finish(1).ok());
    CHECK(f.take(Err::OK, OperationKind::RECOVER).writePossible);
    CHECK(transcript(f) == configureTrace(false, f.hasOffset, OperationKind::RECOVER));
    CHECK(f.device.configTrust() == ConfigTrust::VERIFIED && f.chip.words[1] == 0x0220);
    CHECK(f.chip.words[3] == 0xFE00 && f.chip.words[2] == 0xFC00);

    f.ticking = true;
    f.bus.trace.clear();
    CHECK(f.device.configure(ordered).ok());
    CHECK(transcript(f) == configureTrace(true, f.hasOffset));
    // Unannounced THIGH drift crosses the live pair. A mode change must
    // stop at preflight and preserve the previously verified target.
    f.chip.words[2] = 0xFC00;
    f.bus.trace.clear();
    CHECK(f.device.configure(crossed).is(Err::CONFIG_MISMATCH));
    CHECK(transcript(f) == "R0F R04 R01 R03 R02");
    CHECK(f.device.configTrust() == ConfigTrust::DIRTY);
    sameSettings(f.device.desiredSettings(), ordered.settings);
  }
}

void profileReplayParity() {
  for (const auto model : {Model::TMP116, Model::TMP116N, Model::TMP117, Model::TMP117M,
                           Model::TMP117N, Model::TMP119}) {
    Fixture f(model), sync(model);
    sync.ticking = true;
    CHECK(sync.device.begin(sync.config).ok());
    CHECK(f.device.bind(f.config).ok());
    CHECK(f.device.startInitialize(0, 1000, f.token).inProgress() && f.bus.trace.empty());
    CHECK(f.finish(1).ok());
    CHECK(transcript(f) == initialTrace(f.hasOffset) && transcript(f) == transcript(sync));
    const auto initial = f.take(Err::OK, OperationKind::INITIALIZE);
    CHECK(initial.lastRead && initial.lastRead->raw == 0x0220 && initial.writePossible);
    CHECK(f.chip.words[7] == 0x1234);

    for (bool therm : {true, false}) {
      f.bus.trace.clear();
      sync.bus.trace.clear();
      auto target = therm ? thermTarget(f) : alertTarget(f);
      auto syncTarget = therm ? thermTarget(sync) : alertTarget(sync);
      CHECK(sync.device.configure(syncTarget).ok());
      CHECK(f.device.startConfigure(target, 0, 1000, f.token).inProgress());
      target.settings = {};  // Accepted request owns its settings.
      CHECK(f.finish().ok() && transcript(f) == configureTrace(therm, f.hasOffset));
      CHECK(transcript(f) == transcript(sync) && f.chip.words == sync.chip.words);
      const auto result = f.take(Err::OK, OperationKind::CONFIGURE);
      const auto profile = f.device.getSettingsSnapshot();
      sameSettings(profile.desired, syncTarget.settings);
      CHECK(profile.trust == ConfigTrust::VERIFIED && profile.dirtyReason == DirtyReason::NONE);
      CHECK(result.lastRead && result.lastRead->raw == (therm ? 0x05DC : 0x0220));
      CHECK(profile.high && profile.high->raw == (therm ? 0x0180 : 0xFC00));
      CHECK(profile.low && profile.low->raw == (therm ? 0xFF00 : 0xFE00));
      CHECK(profile.offset.has_value() == f.hasOffset);
      CHECK(f.chip.words[7] == (f.hasOffset ? 0xFFE0 : 0x1234));

      f.bus.trace.clear();
      sync.bus.trace.clear();
      // Drift the polarity, both limits and any owned calibration before recovery.
      for (auto fixture : {&f, &sync}) {
        fixture->chip.words[1] ^= 0x0008;
        ++fixture->chip.words[2];
        ++fixture->chip.words[3];
        if (therm && fixture->hasOffset) fixture->chip.words[7] = 0x1234;
      }
      const auto expectedRecovery = therm
          ? std::string("R0F R04 R01 R03 R02 W01=05DC R01 W03=FF00 R03 W02=0180 R02") +
                (f.hasOffset ? " W07=FFE0 R07" : "") + " R01 W01=05DC R01"
          : std::string("R0F R04 R01 R03 R02 W01=0620 R01 W02=FC00 R02 W03=FE00 R03") +
                (f.hasOffset ? " R07" : "") + " R01 W01=0220 R01";
      CHECK(sync.device.recover().ok());
      CHECK(f.device.startRecover(0, 1000, f.token).inProgress());
      CHECK(f.finish(1).ok() && transcript(f) == expectedRecovery && transcript(sync) == expectedRecovery);
      CHECK(f.take(Err::OK, OperationKind::RECOVER).writePossible);
      CHECK(f.chip.words[1] == (therm ? 0x05DC : 0x0220));
      CHECK(f.chip.words[2] == (therm ? 0x0180 : 0xFC00) && f.chip.words[3] == (therm ? 0xFF00 : 0xFE00));
      CHECK(f.chip.words[7] == (f.hasOffset ? 0xFFE0 : 0x1234));
    }
    if (!f.hasOffset) continue;

    // Unexplained drift of the released calibration stops this replay.
    f.chip.words[7] = 0x0040;
    f.bus.trace.clear();
    CHECK(f.device.startRecover(0, 1000, f.token).inProgress());
    CHECK(f.finish().is(Err::CONFIG_MISMATCH));
    auto drift = f.take(Err::CONFIG_MISMATCH, OperationKind::RECOVER);
    CHECK(drift.lastRead && drift.lastRead->pointer == 7 && drift.lastRead->raw == 0x0040);
    CHECK(!f.device.isInitialized() && f.chip.words[7] == 0x0040);
    f.bus.trace.clear();
    CHECK(f.device.startRecover(0, 1000, f.token).inProgress());
    CHECK(f.finish().ok() && transcript(f).find("W07") == std::string::npos);
    f.take(Err::OK, OperationKind::RECOVER);
    auto zero = alertTarget(f);
    zero.settings.managedOffsetCounts = 0;
    f.bus.trace.clear();
    CHECK(f.device.startConfigure(zero, 0, 1000, f.token).inProgress());
    CHECK(f.finish().ok() && transcript(f).find("W07=0000 R07") != std::string::npos);
    f.take(Err::OK, OperationKind::CONFIGURE);
  }
}

void startupAndGuardAcrossTurns(Model model) {
  Fixture f(model);
  f.config.clockResolutionMs = 10;
  f.tick = 40;
  CHECK(f.device.bind(f.config).ok());
  CHECK(f.device.startInitialize(0, 39, f.token).inProgress());
  f.tick = 50;
  CHECK(f.poll(1).is(Err::OPERATION_TIMEOUT));  // Earliest safe guard is exactly expiry.
  CHECK(!f.device.getOperationSnapshot().nextPollAtMs);
  CHECK(f.take(Err::OPERATION_TIMEOUT, OperationKind::INITIALIZE).callbackCount == 1);
  f.bus.trace.clear();
  CHECK(f.device.startInitialize(0, 5000, f.token).inProgress());
  CHECK(f.poll(1).inProgress() && transcript(f) == "R0F");
  CHECK(f.device.getOperationSnapshot().nextPollAtMs == 70u);
  f.tick = 60;
  CHECK(f.poll(255).inProgress() && transcript(f) == "R0F");
  CHECK(f.device.getOperationSnapshot().nextPollAtMs == 70u);
  CHECK(f.device.cancel().is(Err::CANCELLED));
  CHECK(!f.device.getOperationSnapshot().nextPollAtMs);
  f.take(Err::CANCELLED, OperationKind::INITIALIZE);

  f.bus.trace.clear();
  f.tick = 100;
  CHECK(f.device.startRecover(0, 5000, f.token).inProgress());
  CHECK(f.poll(1).inProgress() && transcript(f) == "R0F");
  CHECK(f.device.getOperationSnapshot().nextPollAtMs == 120u);
  f.tick = 110;
  CHECK(f.poll(255).inProgress() && transcript(f) == "R0F");
  f.tick = 120;
  f.chip.words[4] = 0x4000;
  CHECK(f.poll(255).inProgress() && transcript(f) == "R0F R04");
  CHECK(f.device.getSettingsSnapshot().startupReady && f.device.getOperationSnapshot().nextPollAtMs == 140u);
  f.chip.words[4] = 0;
  f.tick = 130;
  CHECK(f.poll(255).inProgress() && f.bus.trace.size() == 2);
  f.tick = 140;
  f.chip.words[1] = 0xB220;  // HIGH/ready plus BUSY revokes the guard.
  CHECK(f.poll(255).inProgress() && transcript(f) == "R0F R04 R04 R01");
  CHECK(f.device.getOperationSnapshot().nextPollAtMs == 160u);
  f.chip.words[1] = 0x0220;
  f.tick = 150;
  CHECK(f.poll(255).inProgress() && f.bus.trace.size() == 4);
  f.tick = 160;
  CHECK(f.finish().ok());
  CHECK(transcript(f) == initialTrace(f.hasOffset, true));
  auto result = f.take(Err::OK, OperationKind::RECOVER);
  CHECK((result.observedFlags & 0xA000) == 0xA000 && f.device.getAlertStatus().pendingHigh);
  Sample sample;
  CHECK(f.device.tryReadFresh(sample).is(Err::MEASUREMENT_NOT_READY));

  f.bus.trace.clear();
  CHECK(f.device.invalidateDeviceState().ok());
  CHECK(f.device.startRecover(0, 5000, f.token).inProgress());
  f.chip.words[4] = 0xC000;
  CHECK(f.finish().is(Err::EEPROM_UNSAFE) && transcript(f) == "R0F R04");
  CHECK(!f.take(Err::EEPROM_UNSAFE, OperationKind::RECOVER).writePossible);
  f.chip.words[4] = 0;
  CHECK(f.device.invalidateDeviceState().ok());
  f.bus.trace.clear();
  f.chip.words[15] = f.hasOffset ? 0x1116 : 0x0117;
  CHECK(f.device.startRecover(0, 5000, f.token).inProgress());
  CHECK(f.finish().is(Err::IDENTITY_MISMATCH) && transcript(f) == "R0F");
  f.take(Err::IDENTITY_MISMATCH, OperationKind::RECOVER);
  f.chip.words[15] = f.hasOffset ? 0x2117 : 0x1116;
  f.bus.trace.clear();
  CHECK(f.device.startRecover(0, 5000, f.token).inProgress());
  CHECK(f.finish().ok());
  f.take(Err::OK, OperationKind::RECOVER);
  f.bus.trace.clear();
  CHECK(f.device.startConfigure(f.config, 0, 5000, f.token).inProgress());
  CHECK(f.finish().ok());
  f.take(Err::OK, OperationKind::CONFIGURE);
}

void pendingAddressedReset(Model model) {
  Fixture f(model);
  f.begin();
  f.bus.script.resize(2);
  f.bus.script.back().status = Status::Error(Err::I2C_NACK_DATA, "ambiguous reset");
  CHECK(f.device.reset().is(Err::I2C_NACK_DATA));
  CHECK(transcript(f) == "R04 W01=0222");
  f.bus.trace.clear();
  CHECK(f.device.startRecover(0, 500, f.token).inProgress());
  f.tick += 2;
  CHECK(f.poll(255).inProgress() && f.bus.trace.empty());
  CHECK(f.device.getOperationSnapshot().nextPollAtMs == f.tick + 1);
  ++f.tick;
  CHECK(f.poll(255).inProgress() && transcript(f) == "R0F");
  CHECK(f.device.getOperationSnapshot().nextPollAtMs == f.tick + 4);
  f.tick += 3;
  CHECK(f.poll(255).inProgress() && transcript(f) == "R0F");
  ++f.tick;
  CHECK(f.finish().ok() && transcript(f) == initialTrace(true));
  f.take(Err::OK, OperationKind::RECOVER);
}

void busyFinalVerification(Model model) {
  Fixture f(model);
  f.begin();
  const auto before = f.device.getSettingsSnapshot();
  auto candidate = f.config;
  candidate.settings.limits = {-640, 3200};
  CHECK(f.device.startConfigure(candidate, 0, 1000, f.token).inProgress());
  const std::size_t finalRead = f.hasOffset ? 15 : 14;
  f.pendingThrough(finalRead - 1);  // The desired mode write has completed.
  CHECK(f.bus.trace.back().tx == (std::vector<std::uint8_t>{1, 2, 0x20}));
  f.chip.words[1] |= 0xB000;
  CHECK(f.poll(255).inProgress() && f.bus.trace.size() == finalRead);
  CHECK(f.device.getOperationSnapshot().nextPollAtMs == f.tick + 2);
  const auto dirty = f.device.getSettingsSnapshot();
  CHECK(dirty.trust == ConfigTrust::DIRTY && dirty.verifiedGeneration == before.verifiedGeneration);
  ++f.tick;
  CHECK(f.poll(255).inProgress() && f.bus.trace.size() == finalRead);
  ++f.tick;
  f.chip.words[1] &= 0xEFFF;
  CHECK(f.poll(255).ok() && f.bus.trace.size() == finalRead + 2);
  CHECK(f.bus.trace[finalRead].tx == std::vector<std::uint8_t>{4});
  CHECK(f.bus.trace[finalRead + 1].tx == std::vector<std::uint8_t>{1});
  const auto result = f.take(Err::OK, OperationKind::CONFIGURE);
  CHECK(result.observedFlags == 0xA000 && result.lastRead && result.lastRead->raw == 0x0220);
  CHECK(result.lastRead->trust == ConfigTrust::VERIFIED && result.lastRead->profileGeneration == before.verifiedGeneration + 1);
  CHECK(f.device.getAlertStatus().pendingHigh);
}

Config prepareChange(Fixture& f, bool enteringTherm) {
  f.begin();
  if (enteringTherm) return thermTarget(f);
  CHECK(f.device.configure(thermTarget(f)).ok());
  f.bus.trace.clear();
  return alertTarget(f);
}

enum class Interruption { CANCEL, ERROR, LATE_OK, IGNORE_WRITE };

struct Injection {
  Interruption stop;
  Err physical = Err::OK;
};

Config startMatrixJob(Fixture& f, bool enteringTherm, OperationKind kind) {
  f.tick = UINT32_MAX - 1000;
  const auto candidate = prepareChange(f, enteringTherm);
  f.tick = UINT32_MAX - 7;  // A pre-wrap sample must retain its generation across recovery.
  f.chip.words[0] = 0x0D00;
  Sample sample;
  CHECK(f.device.readLatest(sample).ok());
  f.bus.trace.clear();
  if (kind == OperationKind::RECOVER) {
    // Own the destination profile, then lose power and reload the old image.
    const auto image = f.chip.words;
    CHECK(f.device.configure(candidate).ok());
    CHECK(f.device.invalidateDeviceState().ok());
    f.chip.loadResetImage(image);
    f.bus.trace.clear();
    CHECK(f.device.startRecover(12345, 500, f.token).inProgress());
  } else {
    CHECK(f.device.startConfigure(candidate, 12345, 500, f.token).inProgress());
  }
  CHECK(f.bus.trace.empty());
  // BUSY appears after the first safe guard. The first CONFIG consumes READY
  // and samples HIGH. The owner must acquire another guard before continuing.
  f.onClock = [&f] {
    if (f.bus.trace.size() == 2) f.chip.words[1] |= 0xB000;
    if (f.bus.trace.size() == 3) f.chip.words[1] &= 0xEFFF;
  };
  return candidate;
}

void checkHistoricalSample(const Fixture& f, bool enteringTherm, std::size_t callbacks) {
  Sample sample;
  CHECK(f.device.getLastSample(sample).ok() && sample.raw == 0x0D00);
  CHECK(sample.timestampValid && sample.observedAtMs == UINT32_MAX - 7);
  CHECK(sample.profileGeneration == (enteringTherm ? 1u : 2u) && sample.configTrust == ConfigTrust::VERIFIED);
  CHECK(!sample.freshConversion && sample.acquisitionKind == ReadKind::LATEST);
  CHECK(f.bus.trace.size() == callbacks);
}

// Derive cumulative effects independently from frames which reached the sensor.
std::uint8_t checkFrameEffects(const Fixture& f, const OperationResult& result) {
  std::uint8_t affected = 0;
  std::uint16_t observed = 0, cleared = 0, possibleLoss = 0;
  bool stickyHigh = false;
  for (const auto& frame : f.bus.trace) {
    const auto pointer = frame.tx[0];
    if (!frame.combinedRead) {
      if (frame.result.is(Err::I2C_NOT_STARTED)) continue;
      switch (pointer) {
        case 1: affected |= 1; break;
        case 3: affected |= 2; break;
        case 2: affected |= 4; break;
        case 7: affected |= 8; break;
        default: CHECK(false);
      }
    } else if (pointer == 1) {
      if (!frame.result.ok()) {
        possibleLoss |= 0xE000;
        continue;
      }
      const auto raw = (frame.rx[0] << 8) | frame.rx[1];
      observed |= raw & 0xE000;
      cleared |= raw & 0x0010 ? 0x2000 : 0xE000;
      if (!(raw & 0x0010) && (raw & 0x8000)) stickyHigh = true;
    }
  }
  CHECK(result.observedFlags == observed && result.readClearMask == cleared);
  CHECK(result.possibleReadClearMask == possibleLoss && result.writePossible == (affected != 0));
  const auto alerts = f.device.getAlertStatus();
  CHECK(alerts.pendingHigh == stickyHigh);
  if (possibleLoss) CHECK(alerts.possibleLoss);
  return affected;
}

void checkLateRead(const Fixture& f, const RegisterObservation& word, std::uint32_t deadline) {
  const auto settings = f.device.getSettingsSnapshot();
  CHECK(word.observedAtMs == deadline);
  CHECK(word.profileGeneration == settings.verifiedGeneration && word.trust == settings.trust);
  CHECK(word.identity.model == f.config.model && word.identity.compatible);
  switch (word.pointer) {
    case 0x0F: CHECK(word.raw == (f.hasOffset ? 0x2117 : 0x1116)); break;
    case 4: CHECK(word.raw == 0); break;
    case 1:
      CHECK((word.raw & 0xA000) == 0xA000);
      CHECK(settings.config && settings.config->raw == word.raw && settings.config->observedAtMs == deadline);
      if (word.raw & 0x0010) CHECK(f.device.getAlertStatus().thermHigh == true);
      break;
    case 2:
    case 3:
    case 7: {
      const auto& observed = word.pointer == 2 ? settings.high : (word.pointer == 3 ? settings.low : settings.offset);
      CHECK(observed && observed->raw == word.raw && observed->observedAtMs == deadline);
      break;
    }
    default: CHECK(false);
  }
}

void checkReplay(const Fixture& f, const SensorSettings& target) {
  CHECK(transcript(f).find("R0F R04 R01 R03 R02 ") == 0);
  unsigned written = 0;
  for (std::size_t i = 0; i < f.bus.trace.size(); ++i) {
    const auto& frame = f.bus.trace[i];
    const auto pointer = frame.tx[0];
    if (!f.hasOffset) CHECK(pointer != 7);
    if (frame.combinedRead) continue;
    CHECK(pointer == 1 || pointer == 2 || pointer == 3 || pointer == 7);
    written |= 1u << pointer;
    CHECK(i + 1 < f.bus.trace.size());
    const auto& read = f.bus.trace[i + 1];
    CHECK(read.combinedRead && read.tx[0] == pointer && read.rx.size() == 2);
    const auto mask = pointer == 1 ? 0x0F : 0xFF;
    CHECK((read.rx[0] & mask) == frame.tx[1] && read.rx[1] == frame.tx[2]);
  }
  // Pointer bits 1, 2, 3 and only a managed 7.
  CHECK(written == (target.managedOffsetCounts ? 0x8Eu : 0x0Eu));
}

void interruptEveryApplyPhase(Model model, OperationKind kind) {
  const Injection cases[] = {
      {Interruption::CANCEL}, {Interruption::LATE_OK}, {Interruption::IGNORE_WRITE},
      {Interruption::ERROR, Err::I2C_NOT_STARTED},
      {Interruption::ERROR, Err::I2C_SHORT_TRANSFER}, {Interruption::ERROR, Err::I2C_NACK_DATA},
      {Interruption::ERROR, Err::I2C_NACK}, {Interruption::ERROR, Err::I2C_TIMEOUT},
      {Interruption::ERROR, Err::I2C_BUS}, {Interruption::ERROR, Err::IN_PROGRESS}};
  for (const bool enteringTherm : {true, false}) {
    Fixture good(model);
    startMatrixJob(good, enteringTherm, kind);
    const auto expectedTrace = configureTrace(enteringTherm, good.hasOffset, kind, true);
    CHECK(good.finish(1).ok() && transcript(good) == expectedTrace);
    for (std::size_t i = 0; i < good.bus.trace.size(); ++i) {
      const auto& frame = good.bus.trace[i];
      for (const auto& injection : cases) {
        const auto stop = injection.stop;
        const bool refused = injection.physical == Err::I2C_NOT_STARTED;
        if (frame.combinedRead && refused) continue;
        if (frame.combinedRead && (stop == Interruption::IGNORE_WRITE || injection.physical == Err::I2C_NACK_DATA)) continue;
        Fixture f(model);
        const auto candidate = startMatrixJob(f, enteringTherm, kind);
        const auto deadline = f.tick + 500;
        const auto old = f.device.getSettingsSnapshot();
        const auto health = f.device.healthSnapshot();
        f.pendingThrough(i);
        Err expected = Err::CANCELLED;
        if (stop == Interruption::CANCEL) {
          CHECK(f.device.cancel().is(expected));
          CHECK(f.bus.trace.size() == i);
        } else if (stop == Interruption::LATE_OK) {
          f.tick = deadline - 3;
          f.onClock = [&, updateBusy = f.onClock] {
            updateBusy();
            if (f.bus.trace.size() == i + 1) f.tick = deadline;
          };
          if (frame.combinedRead && frame.tx[0] == 1) f.chip.words[1] |= 0xA000;
          expected = Err::OPERATION_TIMEOUT;
          CHECK(f.poll(255).is(expected) && f.bus.trace.size() == i + 1);
          CHECK(f.bus.trace.back().timeoutMs == 3);
        } else if (stop == Interruption::ERROR) {
          expected = injection.physical == Err::IN_PROGRESS ? Err::I2C_ERROR : injection.physical;
          const bool shortTransfer = injection.physical == Err::I2C_SHORT_TRANSFER;
          TransferOutcome fault{Status::Error(injection.physical, "injected at frame", 73)};
          if (frame.combinedRead) {
            fault.receivedBytes = shortTransfer ? 1u : 0u;
            fault.consumeOnFailure = true;
          } else if (!refused && !shortTransfer) {
            fault.failedWriteWord = 0x0400;
          }
          const auto prior = f.chip.words;
          f.bus.script.push_back(fault);
          CHECK(f.finish().is(expected) && f.bus.trace.size() == i + 1);
          CHECK(f.bus.trace.back().result.is(injection.physical));
          if (!frame.combinedRead && (refused || shortTransfer)) CHECK(f.chip.words == prior);
          if (fault.failedWriteWord) CHECK(f.chip.words[frame.tx[0]] == *fault.failedWriteWord);
        } else {
          const auto requested = (frame.tx[1] << 8) | frame.tx[2];
          const auto stored = f.chip.words[frame.tx[0]];
          if (requested == (frame.tx[0] == 1 ? stored & 0x0FFF : stored)) {
            // A same-word ACK cannot expose this failure by readback.
            CHECK(f.device.cancel().is(Err::CANCELLED));
            f.take(Err::CANCELLED, kind);
            continue;
          }
          TransferOutcome ignored;
          ignored.ignoreSuccessfulWrite = true;
          f.bus.script.push_back(ignored);
          expected = Err::CONFIG_MISMATCH;
          CHECK(f.finish().is(expected) && f.bus.trace.size() == i + 2);
          CHECK(f.bus.trace[i].tx == frame.tx && f.bus.trace.back().tx[0] == frame.tx[0]);
        }

        f.onClock = {};
        const auto actualTrace = transcript(f);
        CHECK(expectedTrace.compare(0, actualTrace.size(), actualTrace) == 0);
        const auto result = f.take(expected, kind);
        const auto affected = checkFrameEffects(f, result);
        CHECK(result.writeRefusal.has_value() == refused);
        CHECK(result.targetAttemptCount() == f.bus.trace.size() - unsigned(refused));
        const auto physicalFailures = stop == Interruption::ERROR && !refused ? 1u : 0u;
        const auto after = f.device.healthSnapshot();
        CHECK(after.totalFailures == health.totalFailures + physicalFailures);
        CHECK(after.totalSuccess == health.totalSuccess + result.targetAttemptCount() - physicalFailures);
        CHECK(result.lastPhysicalStatus.has_value() == !f.bus.trace.empty());
        if (refused) {
          CHECK(result.writeRefusal->is(Err::I2C_NOT_STARTED) && result.writeRefusal->detail == 73);
          CHECK(result.lastPhysicalStatus->ok() && !result.lastRead && result.status.detail == 73);
        } else if (stop == Interruption::ERROR) {
          CHECK(result.lastPhysicalStatus->is(expected) && result.lastPhysicalStatus->detail == 73);
          CHECK(!result.lastRead && result.status.detail == 73);
          CHECK(after.lastError.is(expected) && after.lastError.detail == 73);
          CHECK(after.lastErrorMsValid && after.lastErrorMs == f.tick);
        } else if (!f.bus.trace.empty()) {
          const auto& last = f.bus.trace.back();
          CHECK(result.lastPhysicalStatus->ok() && result.lastRead.has_value() == last.combinedRead);
          if (last.combinedRead) {
            CHECK(result.lastRead->pointer == last.tx[0]);
            CHECK(result.lastRead->raw == ((last.rx[0] << 8) | last.rx[1]));
            if (stop == Interruption::LATE_OK) checkLateRead(f, *result.lastRead, deadline);
          }
          if (stop == Interruption::LATE_OK) CHECK(after.lastSuccessMsValid && after.lastSuccessMs == deadline);
        }
        const auto& target = affected ? candidate.settings : old.desired;
        const auto partial = f.device.getSettingsSnapshot();
        sameSettings(partial.desired, target);
        CHECK(partial.trust == (affected ? ConfigTrust::DIRTY : old.trust));
        CHECK(f.device.isInitialized() == (kind == OperationKind::CONFIGURE));
        CHECK(partial.affectedFields == affected && partial.verifiedGeneration == old.verifiedGeneration);
        CHECK(partial.verifiedAtMs == old.verifiedAtMs);
        auto cause = affected ? DirtyReason::INCOMPLETE_APPLY : DirtyReason::NONE;
        if (stop == Interruption::IGNORE_WRITE) cause = DirtyReason::READBACK_MISMATCH;
        if (!frame.combinedRead && physicalFailures) cause = DirtyReason::AMBIGUOUS_WRITE;
        CHECK(partial.dirtyReason == cause && !partial.readyPending);
        checkHistoricalSample(f, enteringTherm, result.callbackCount);
        f.bus.trace.clear();
        f.chip.words[1] &= 0xEFFF;  // A deliberately interrupted BUSY interval has elapsed.
        CHECK(f.device.startRecover(0, 500, f.token).inProgress() && f.bus.trace.empty());
        CHECK(f.finish().ok());
        const auto replay = f.take(Err::OK, OperationKind::RECOVER);
        CHECK(replay.writePossible && replay.targetAttemptCount() == f.bus.trace.size());
        checkReplay(f, target);
        CHECK(f.device.healthSnapshot().totalSuccess == after.totalSuccess + replay.targetAttemptCount());
        CHECK(f.device.healthSnapshot().totalFailures == after.totalFailures);
        const auto restored = f.device.getSettingsSnapshot();
        sameSettings(restored.desired, target);
        CHECK(f.device.isInitialized() && restored.dirtyReason == DirtyReason::NONE && !restored.affectedFields);
        CHECK(restored.trust == ConfigTrust::VERIFIED && restored.verifiedGeneration == old.verifiedGeneration + 1);
        CHECK((f.chip.words[1] & 0x0FFF) == (target.alertMode == AlertMode::THERM ? 0x05DC : 0x0220));
        CHECK(f.chip.words[3] == static_cast<std::uint16_t>(target.limits.lowCounts));
        CHECK(f.chip.words[2] == static_cast<std::uint16_t>(target.limits.highCounts));
        CHECK(restored.config && (restored.config->raw & 0x0FFF) == (f.chip.words[1] & 0x0FFF));
        CHECK(restored.low && restored.low->raw == f.chip.words[3]);
        CHECK(restored.high && restored.high->raw == f.chip.words[2]);
        if (f.hasOffset) {
          CHECK(f.chip.words[7] == (target.managedOffsetCounts || !enteringTherm ? 0xFFE0 : 0x1234));
          CHECK(restored.offset && restored.offset->raw == f.chip.words[7]);
        } else {
          CHECK(!restored.offset && f.chip.words[7] == 0x1234);
        }
        checkHistoricalSample(f, enteringTherm, replay.callbackCount);
      }
    }
  }
}

// A continuous THERM profile moves from [0, 10] to [15, 20] C. Model both
// a partial TLOW write and a completed OFFSET write with no acknowledgement.
void lostWordAck(Model model, bool offset) {
  for (const bool sync : {false, true}) {
    Fixture f(model);
    f.config.settings.alertMode = AlertMode::THERM;
    f.config.settings.limits = {0, 1280};
    f.begin();
    const auto health = f.device.healthSnapshot();
    auto candidate = f.config;
    candidate.settings.limits = {1920, 2560};
    if (offset) candidate.settings.managedOffsetCounts = 128;
    const auto attempts = offset ? 12u : 10u;
    f.bus.script.resize(attempts);
    f.bus.script.back().status = Status::Error(Err::I2C_TIMEOUT, "lost write ACK");
    f.bus.script.back().failedWriteWord = offset ? 0x0080 : 0x0700;
    if (sync) {
      CHECK(f.device.configure(candidate).is(Err::I2C_TIMEOUT));
    } else {
      CHECK(f.device.startConfigure(candidate, 0, 500, f.token).inProgress() && f.bus.trace.empty());
      CHECK(f.finish(1).is(Err::I2C_TIMEOUT));
      const auto result = f.take(Err::I2C_TIMEOUT, OperationKind::CONFIGURE);
      CHECK(result.writePossible && result.targetAttemptCount() == attempts && !result.lastRead);
      CHECK(result.lastPhysicalStatus && result.lastPhysicalStatus->is(Err::I2C_TIMEOUT));
    }
    CHECK(transcript(f) == std::string("R0F R04 R01 R03 R02 W01=0630 R01 W02=0A00 R02 W03=0780") +
                               (offset ? " R03 W07=0080" : ""));
    CHECK(f.device.healthSnapshot().totalFailures == health.totalFailures + 1);
    CHECK(f.device.healthSnapshot().totalSuccess == health.totalSuccess + attempts - 1);
    CHECK(f.chip.words[1] == 0x0630 && f.chip.words[2] == 0x0A00);
    CHECK(f.chip.words[3] == (offset ? 0x0780 : 0x0700) && f.chip.words[7] == (offset ? 0x0080 : 0x1234));
    const auto dirty = f.device.getSettingsSnapshot();
    sameSettings(dirty.desired, candidate.settings);
    CHECK(dirty.trust == ConfigTrust::DIRTY && dirty.dirtyReason == DirtyReason::AMBIGUOUS_WRITE);
    CHECK(dirty.verifiedGeneration == 1 && dirty.affectedFields == (offset ? 0x0F : 0x07));
    CHECK(dirty.high && dirty.high->raw == 0x0A00);
    if (offset) CHECK(!dirty.offset && dirty.low && dirty.low->raw == 0x0780);
    else CHECK(!dirty.low);

    f.bus.trace.clear();
    if (sync) {
      CHECK(f.device.recover().ok());
    } else {
      CHECK(f.device.startRecover(0, 500, f.token).inProgress() && f.bus.trace.empty());
      CHECK(f.finish(1).ok() && f.take(Err::OK, OperationKind::RECOVER).writePossible);
    }
    CHECK(transcript(f) == std::string("R0F R04 R01 R03 R02 W01=0630 R01 W03=0780 R03 W02=0A00 R02") +
                               (offset ? " W07=0080 R07" : f.hasOffset ? " R07" : "") + " R01 W01=0230 R01");
    const auto restored = f.device.getSettingsSnapshot();
    CHECK(restored.trust == ConfigTrust::VERIFIED && restored.verifiedGeneration == 2 && !restored.affectedFields);
    CHECK(restored.config && restored.config->raw == 0x0230 && restored.low && restored.low->raw == 0x0780);
    CHECK(restored.high && restored.high->raw == 0x0A00 && restored.offset.has_value() == f.hasOffset);
    if (f.hasOffset) CHECK(restored.offset->raw == (offset ? 0x0080 : 0x1234));
  }
}

void refusedApplyWrite(Model model) {
  const auto refusal = Status::Error(Err::I2C_NOT_STARTED, "route refused", 73);
  for (bool later : {false, true}) {
    for (bool late : {false, true}) {
      Fixture f(model);
      f.begin();
      const auto old = f.device.getSettingsSnapshot();
      const auto candidate = thermTarget(f);
      f.chip.words[1] |= 0x2000;
      const auto deadline = f.tick + 500;
      CHECK(f.device.startConfigure(candidate, 0, 500, f.token).inProgress());
      const auto attempts = later ? 7u : 5u;  // Optionally complete shutdown and read it back.
      f.pendingThrough(attempts);
      const auto health = f.device.healthSnapshot();
      f.bus.script.push_back({refusal});
      f.onClock = [&] {
        if (late && f.bus.trace.size() > attempts) f.tick = deadline;
      };
      const auto expected = late ? Err::OPERATION_TIMEOUT : Err::I2C_NOT_STARTED;
      CHECK(f.poll(255).is(expected));
      f.onClock = {};
      CHECK(f.device.getOperationSnapshot().writePossible == later);
      const auto result = f.take(expected, OperationKind::CONFIGURE);
      CHECK(result.callbackCount == attempts + 1 && result.targetAttemptCount() == attempts);
      CHECK(result.writeRefusal && result.writeRefusal->is(Err::I2C_NOT_STARTED) && result.writeRefusal->detail == 73);
      CHECK(result.writePossible == later && result.lastPhysicalStatus && result.lastPhysicalStatus->ok());
      CHECK(!result.lastRead && !f.bus.trace.back().combinedRead);
      const auto after = f.device.healthSnapshot();
      CHECK(after.totalSuccess == health.totalSuccess && after.totalFailures == health.totalFailures);
      CHECK(after.consecutiveFailures == health.consecutiveFailures && after.lastError.is(Err::OK));
      CHECK(after.lastSuccessMs == health.lastSuccessMs && !after.lastErrorMsValid);
      const auto partial = f.device.getSettingsSnapshot();
      sameSettings(partial.desired, later ? candidate.settings : old.desired);
      CHECK(partial.trust == (later ? ConfigTrust::DIRTY : ConfigTrust::VERIFIED));
      CHECK(partial.dirtyReason == (later ? DirtyReason::INCOMPLETE_APPLY : DirtyReason::NONE));
      CHECK(partial.affectedFields == (later ? static_cast<unsigned>(SettingsField::CONFIG) : 0u));
      CHECK(partial.verifiedGeneration == old.verifiedGeneration && partial.readyPending == !later);
      CHECK(partial.config && (later || partial.verificationReads == old.verificationReads));
    }
  }
  Fixture sync(model);
  sync.begin();
  sync.bus.script.resize(6);
  sync.bus.script.back().status = refusal;
  sync.ticking = true;
  CHECK(sync.device.configure(thermTarget(sync)).is(Err::I2C_NOT_STARTED));
  sameSettings(sync.device.desiredSettings(), sync.config.settings);
  CHECK(sync.device.configTrust() == ConfigTrust::VERIFIED);
}

void refusedReset(Model model) {
  for (bool verified : {true, false}) {
    Fixture f(model);
    if (verified) f.begin();
    else CHECK(f.device.bind(f.config).ok());
    f.ticking = true;
    f.bus.script.resize(verified ? 2 : 4);
    f.bus.script.back().status = Status::Error(Err::I2C_NOT_STARTED, "no target grant");
    const auto status = verified ? f.device.reset() : f.device.resetUnverified();
    CHECK(status.is(Err::I2C_NOT_STARTED) && !f.bus.trace.back().combinedRead);
    CHECK(!f.device.isInitialized() && f.device.configTrust() == ConfigTrust::UNKNOWN);
    CHECK(!f.device.getSettingsSnapshot().startupReady && !f.device.healthSnapshot().totalFailures);
    f.bus.trace.clear();
    f.ticking = false;
    CHECK(f.device.startRecover(0, 500, f.token).inProgress());
    CHECK(f.poll(1).inProgress() && transcript(f) == "R0F");  // No reset command wait.
    CHECK(f.device.getOperationSnapshot().nextPollAtMs == f.tick + 4);  // Startup still required.
    CHECK(f.device.cancel().is(Err::CANCELLED));
    f.take(Err::CANCELLED, OperationKind::RECOVER);
  }
}

void deadlineAtFirstWrite(Model model) {
  for (bool invoked : {false, true}) {
    for (bool nack : {false, true}) {
      Fixture f(model);
      f.begin();
      f.chip.words[0] = 0x0D00;
      Sample cached{};
      CHECK(f.device.readLatest(cached).ok());
      f.bus.trace.clear();
      const auto old = f.device.getSettingsSnapshot();
      const auto candidate = thermTarget(f);
      const auto deadline = f.tick + 100;
      CHECK(f.device.startConfigure(candidate, 0, 100, f.token).inProgress());
      f.pendingThrough(5);
      CHECK(transcript(f) == "R0F R04 R01 R03 R02");
      f.tick = deadline - 2;
      if (nack) f.bus.script.push_back({Status::Error(Err::I2C_NACK_DATA, "late data NACK")});
      unsigned timeChecks = 0;
      f.onClock = [&] {
        ++timeChecks;
        // The second clock check before the first write is at frame authorization.
        if ((invoked && f.bus.trace.size() == 6) || (!invoked && timeChecks == 2)) f.tick = deadline;
      };
      CHECK(f.poll(1).is(Err::OPERATION_TIMEOUT));
      f.onClock = {};
      const auto result = f.take(Err::OPERATION_TIMEOUT, OperationKind::CONFIGURE);
      CHECK(result.callbackCount == (invoked ? 6u : 5u) && result.writePossible == invoked);
      CHECK(!result.writeRefusal && result.targetAttemptCount() == result.callbackCount);
      CHECK(result.lastPhysicalStatus && result.lastPhysicalStatus->is(invoked && nack ? Err::I2C_NACK_DATA : Err::OK));
      CHECK(result.lastRead.has_value() == !invoked);
      if (invoked) CHECK(f.bus.trace.back().timeoutMs == 2);
      else CHECK(result.lastRead->pointer == 2);
      const auto partial = f.device.getSettingsSnapshot();
      sameSettings(partial.desired, invoked ? candidate.settings : old.desired);
      CHECK(partial.trust == (invoked ? ConfigTrust::DIRTY : ConfigTrust::VERIFIED));
      CHECK(partial.verifiedGeneration == old.verifiedGeneration);
      Sample after;
      CHECK(f.device.getLastSample(after).ok() && after.raw == cached.raw && after.observedAtMs == cached.observedAtMs);
    }
  }
}

void pollDeadlineAndPublication() {
  for (bool deferred : {false, true}) {
    for (bool shortRead : {false, true}) {
      if (deferred && shortRead) continue;  // A timely physical error is already terminal.
      Fixture f;
      CHECK(f.device.bind(f.config).ok());
      f.tick = 0xFFFFFFF8u;
      CHECK(f.device.startInitialize(0, 12, f.token).inProgress());
      CHECK(f.poll(0).inProgress() && f.bus.trace.empty());
      CHECK(f.poll(1).inProgress() && f.bus.trace.size() == 1);
      f.tick += 4;
      while (f.bus.trace.size() < 14) {
        const auto count = f.bus.trace.size();
        CHECK(f.poll(1).inProgress() && f.bus.trace.size() == count + 1);
      }
      f.tick = 1;
      f.chip.words[1] |= 0xA000;
      if (shortRead) f.bus.script.push_back({Status::Error(Err::I2C_SHORT_TRANSFER, "late short"), 1, true});
      unsigned afterRead = 0;
      f.onClock = [&] {
        if (f.bus.trace.size() == 15 && ++afterRead > (deferred ? 1u : 0u)) f.tick = 4;
      };
      CHECK(f.poll(255).is(Err::OPERATION_TIMEOUT));
      f.onClock = {};
      CHECK(f.bus.trace.back().timeoutMs == 3 && f.bus.trace.size() == 15);
      AlertStatus alerts;
      if (deferred) CHECK(f.device.takeAlertEvents(alerts).ok());
      const auto result = f.take(Err::OPERATION_TIMEOUT, OperationKind::INITIALIZE);
      if (!deferred) CHECK(f.device.takeAlertEvents(alerts).ok());
      CHECK(!f.device.isInitialized() && f.device.configTrust() == ConfigTrust::DIRTY);
      const auto settings = f.device.getSettingsSnapshot();
      CHECK(!settings.verifiedAtMs && settings.verifiedGeneration == 0);
      CHECK(result.lastPhysicalStatus && result.lastPhysicalStatus->is(shortRead ? Err::I2C_SHORT_TRANSFER : Err::OK));
      CHECK(result.lastRead.has_value() == !shortRead && result.writePossible);
      CHECK(f.device.healthSnapshot().totalSuccess == (shortRead ? 14u : 15u));
      CHECK(f.device.healthSnapshot().totalFailures == (shortRead ? 1u : 0u));
      if (shortRead) {
        CHECK(result.possibleReadClearMask == 0xE000 && alerts.possibleLoss);
      } else {
        CHECK(result.lastRead->pointer == 1 && result.lastRead->raw == 0xA220);
        CHECK(result.lastRead->observedAtMs == (deferred ? 1u : 4u));
        CHECK(result.lastRead->trust == ConfigTrust::DIRTY && result.lastRead->profileGeneration == 0);
        CHECK(settings.config && settings.config->raw == 0xA220 && settings.config->high && settings.config->dataReady);
        CHECK(result.readClearMask == 0xE000 && result.observedFlags == 0xA000 && alerts.pendingHigh);
      }
      Sample sample;
      CHECK(f.device.getLastSample(sample).is(Err::MEASUREMENT_NOT_READY));
    }
  }
}

void waitAndDispatchBounds() {
  Fixture f;
  CHECK(f.device.bind(f.config).ok());
  CHECK(f.device.startInitialize(0, 5000, f.token).inProgress());
  CHECK(f.poll(255).inProgress() && transcript(f) == "R0F");
  for (unsigned i = 0; i < 1000000; ++i) CHECK(f.poll(255).inProgress());
  CHECK(f.poll(0).inProgress() && f.poll(1).is(Err::WORK_LIMIT));
  CHECK(f.take(Err::WORK_LIMIT, OperationKind::INITIALIZE).callbackCount == 1);
  f.bus.trace.clear();
  f.chip.words[4] = 0x4000;
  CHECK(f.device.startRecover(0, 5000, f.token).inProgress());
  CHECK(f.poll(255).inProgress() && f.bus.trace.size() == 1);
  f.tick += 4;
  auto status = f.poll(255);
  for (unsigned i = 0; status.inProgress() && i < 256; ++i) {
    const auto count = f.bus.trace.size();
    f.tick += 2;
    status = f.poll(255);
    CHECK(f.bus.trace.size() == count + 1);
  }
  CHECK(status.is(Err::WORK_LIMIT));
  const auto result = f.take(Err::WORK_LIMIT, OperationKind::RECOVER);
  CHECK(result.callbackCount == 256 && !result.writePossible);
  CHECK(result.lastRead && result.lastRead->pointer == 4 && result.lastRead->raw == 0x4000);
}

}  // namespace

int main() {
  profileReplayParity();
  crossedLimitTransitions();
  for (auto model : {Model::TMP116, Model::TMP116N, Model::TMP117, Model::TMP117M, Model::TMP117N, Model::TMP119}) {
    startupAndGuardAcrossTurns(model);
    busyFinalVerification(model);
    refusedApplyWrite(model);
    interruptEveryApplyPhase(model, OperationKind::CONFIGURE);
    interruptEveryApplyPhase(model, OperationKind::RECOVER);
    lostWordAck(model, false);
    deadlineAtFirstWrite(model);
    if (model != Model::TMP116 && model != Model::TMP116N) {
      lostWordAck(model, true);
      pendingAddressedReset(model);
      refusedReset(model);
    }
  }
  pollDeadlineAndPublication();
  waitAndDispatchBounds();
}
