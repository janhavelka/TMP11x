#include "TMP11x/TMP11x.h"
#include "support/FakeTmp11xDevice.h"

#include <cstdio>
#include <cstdlib>
#include <functional>
#include <vector>

namespace {

using namespace ::TMP11x;
using namespace ::TMP11x::test;
using Device = ::TMP11x::TMP11x;

#define CHECK(condition) do { if (!(condition)) { \
  std::fprintf(stderr, "%s:%d: %s\n", __func__, __LINE__, #condition); \
  std::exit(EXIT_FAILURE); \
} } while (false)

constexpr Model models[]{Model::TMP116, Model::TMP116N, Model::TMP117,
                         Model::TMP117M, Model::TMP117N, Model::TMP119};

// Eight active conversions at 17 or 17.5 ms, plus one floor-clock tick.
unsigned shotWaitMs(Model model) {
  return model == Model::TMP116 || model == Model::TMP116N ? 137u : 141u;
}

struct Fixture {
  FakeTmp11xDevice chip;
  FakeTmp11xBus bus;
  Config config;
  Device device;
  OperationToken token;
  std::uint32_t tick = 0;
  bool ticking = false;
  bool failWrite = false;
  std::function<void()> onClock;

  Fixture(Mode mode, Model model) : chip(model) {
    config.model = model;
    config.settings.mode = mode;
    config.settings.limits.highCounts = 2560;
    config.i2cAddress = 0x48;
    config.i2cUser = this;
    config.timeUser = this;
    config.nowMs = [](void* user) {
      auto& f = *static_cast<Fixture*>(user);
      if (f.onClock) f.onClock();
      const auto now = f.tick;
      if (f.ticking) ++f.tick;
      return now;
    };
    config.i2cWriteRead = [](std::uint8_t addr, const std::uint8_t* tx, std::size_t n,
                             std::uint8_t* rx, std::size_t m, std::uint32_t ms, void* user) {
      return FakeTmp11xBus::writeRead(addr, tx, n, rx, m, ms, &static_cast<Fixture*>(user)->bus);
    };
    config.i2cWrite = [](std::uint8_t addr, const std::uint8_t* tx, std::size_t n,
                         std::uint32_t ms, void* user) {
      auto& f = *static_cast<Fixture*>(user);
      if (f.failWrite) {
        f.bus.script.push_back({Status::Error(Err::I2C_NACK_DATA, "ambiguous write")});
        f.failWrite = false;
      }
      return FakeTmp11xBus::write(addr, tx, n, ms, &f.bus);
    };
    chip.words[0] = 0x8000;
    chip.words[15] = model == Model::TMP116 || model == Model::TMP116N ? 0x1116 : 0x2117;
    CHECK(bus.attach(config.i2cAddress, chip));
  }

  void begin() {
    ticking = true;
    CHECK(device.begin(config).ok());
    ticking = false;
    bus.trace.clear();
  }

  void start(ReadKind kind, std::uint32_t timeout = 3000) {
    const auto count = bus.trace.size();
    CHECK(device.startRead(kind, 0x55555555u, timeout, token).inProgress());
    CHECK(bus.trace.size() == count);
  }

  // A single owner turn. Assert the complete pointer/write bytes and the received
  // word, so a misplaced write, wrong address or reliance on an old pointer fails.
  void frame(int pointer, std::uint16_t word, Err expected = Err::IN_PROGRESS) {
    const auto count = bus.trace.size();
    CHECK(device.poll(count % 2 ? UINT32_MAX : 0u, 1).is(expected));
    CHECK(bus.trace.size() == count + 1);
    const auto& transfer = bus.trace.back();
    CHECK(transfer.address == config.i2cAddress && transfer.tx[0] == std::abs(pointer));
    CHECK(transfer.combinedRead == (pointer >= 0));
    CHECK(transfer.tx.size() == (pointer >= 0 ? 1u : 3u));
    CHECK(transfer.rxLen == (pointer >= 0 ? 2u : 0u));
    CHECK(transfer.timeoutMs > 0 && transfer.timeoutMs <= config.i2cTimeoutMs);
    if (pointer >= 0 && !transfer.result.ok()) {
      CHECK(transfer.rx.size() < 2);
      return;
    }
    const auto& bytes = pointer >= 0 ? transfer.rx : transfer.tx;
    CHECK(bytes.size() >= 2 && static_cast<unsigned>((bytes[bytes.size() - 2] << 8) | bytes.back()) == word);
  }

  void waitTurn() {
    const auto count = bus.trace.size();
    CHECK(device.poll(0xFFFFFFFFu, 255).inProgress());
    CHECK(bus.trace.size() == count);
  }

  OperationResult take(Err expected, ReadKind kind, unsigned count) {
    OperationResult result;
    CHECK(device.takeResult(token, result).ok());
    CHECK(result.token == token && result.kind == OperationKind::READ && result.readKind == kind);
    CHECK(result.status.is(expected) && result.callbackCount == count);
    CHECK(result.sample.has_value() == (expected == Err::OK));
    return result;
  }

  void prepareShot(std::uint16_t preflight = 0x0620, std::uint32_t timeout = 3000) {
    start(ReadKind::ONE_SHOT, timeout);
    frame(4, 0);
    frame(1, preflight);
    frame(-1, 0x0620);
    frame(1, 0x0620);
  }

  void trigger(std::uint16_t preflight = 0x0620) {
    prepareShot(preflight);
    frame(-1, 0x0E20);
  }

  void expireAfterNextCallback(std::uint32_t expiry, bool afterCompletion = false) {
    const auto next = bus.trace.size() + 1;
    onClock = [this, next, expiry, afterCompletion, seen = 0u]() mutable {
      if (bus.trace.size() == next && ++seen > (afterCompletion ? 1u : 0u)) tick = expiry;
    };
  }
};

void dirtyLatestDeadlines(Model model) {
  Fixture f{Mode::SHUTDOWN, model};
  f.begin();
  f.chip.words[0] = 0xFF80;
  Sample historical;
  CHECK(f.device.readLatest(historical).ok() && historical.celsius == -1.0);
  f.failWrite = true;
  f.ticking = true;
  CHECK(f.device.setLimits({-512, 1500}).is(Err::I2C_NACK_DATA));
  f.ticking = false;
  CHECK(f.device.desiredSettings().mode == Mode::SHUTDOWN && f.device.isInitialized());
  CHECK(f.device.configTrust() == ConfigTrust::DIRTY);
  f.chip.words[0] = 0x0C80;
  for (const bool deferred : {false, true}) {
    if (!deferred) f.tick = 0xFFFFFFF8u;
    const auto start = f.tick;
    f.start(ReadKind::LATEST, 12);
    f.tick += 9;
    const auto completion = deferred ? f.tick : start + 12;
    f.expireAfterNextCallback(start + 12, deferred);
    const auto health = f.device.healthSnapshot();
    f.frame(0, 0x0C80, Err::OPERATION_TIMEOUT);
    f.onClock = {};
    CHECK(f.bus.trace.back().timeoutMs == 3);
    const auto late = f.take(Err::OPERATION_TIMEOUT, ReadKind::LATEST, 1);
    CHECK(late.lastPhysicalStatus && late.lastPhysicalStatus->ok() && late.lastRead);
    CHECK(late.lastRead->pointer == 0 && late.lastRead->raw == 0x0C80 && late.lastRead->observedAtMs == completion);
    CHECK(late.lastRead->trust == ConfigTrust::DIRTY && late.readClearMask == 0x2000 && !late.writePossible);
    CHECK(f.device.healthSnapshot().totalSuccess == health.totalSuccess + 1);
    Sample cached;
    CHECK(f.device.getLastSample(cached).ok() && cached.raw == historical.raw);
    CHECK(cached.observedAtMs == historical.observedAtMs && cached.configTrust == ConfigTrust::VERIFIED);
  }
  f.start(ReadKind::LATEST);
  f.frame(0, 0x0C80, Err::OK);
  const auto timely = f.take(Err::OK, ReadKind::LATEST, 1);
  CHECK(timely.sample->configTrust == ConfigTrust::DIRTY && !timely.sample->freshConversion);
  CHECK(timely.sample->celsius == 25.0 && timely.sample->observedAtMs == f.tick && timely.sample->timestampValid);
  CHECK(timely.sample->profileGeneration == f.device.getSettingsSnapshot().verifiedGeneration);
}

void expiryBeforeTempCallback(Model model) {
  Fixture f{Mode::SHUTDOWN, model};
  f.begin();
  f.chip.words[0] = 0x0D00;
  Sample prior;
  CHECK(f.device.readLatest(prior).ok());
  f.bus.trace.clear();
  const auto health = f.device.healthSnapshot();
  f.tick = 100;
  f.start(ReadKind::LATEST, 12);
  f.chip.words[0] = 0x0C80;
  f.chip.words[1] |= 0x2000;
  // Dispatch at 100, check TEMP at 102, then authorize the callback at 101
  // after wrap. At the next reading (103), the low word alone looks timely.
  f.onClock = [&f, checks = 0u]() mutable {
    ++checks;
    if (checks == 2) f.tick = 102;
    if (checks == 3) f.tick = 101;
    if (checks >= 4) f.tick = 103;
  };
  CHECK(f.device.poll(0, 1).is(Err::OPERATION_TIMEOUT));
  CHECK(f.bus.trace.empty() && (f.chip.words[1] & 0x2000));
  const auto expired = f.take(Err::OPERATION_TIMEOUT, ReadKind::LATEST, 0);
  CHECK(!expired.lastPhysicalStatus && !expired.lastRead && expired.readClearMask == 0);
  CHECK(expired.possibleReadClearMask == 0 && !expired.writePossible);
  const auto after = f.device.healthSnapshot();
  CHECK(after.totalSuccess == health.totalSuccess && after.totalFailures == health.totalFailures);
  Sample cached;
  CHECK(f.device.getLastSample(cached).ok() && cached.raw == prior.raw && cached.observedAtMs == prior.observedAtMs);
}

void sharedBusShots(Model model, bool shutdownReadback) {
  Fixture f{Mode::SHUTDOWN, model};
  f.begin();
  FakeTmp11xDevice peerChip{Model::TMP117};
  peerChip.words[15] = 0x2117;
  peerChip.words[0] = 0x0123;
  Device peer;
  Config peerConfig = f.config;
  peerConfig.model = Model::TMP117;
  peerConfig.settings.mode = Mode::CONTINUOUS;
  peerConfig.i2cAddress = 0x49;
  CHECK(f.bus.attach(0x49, peerChip));
  f.ticking = true;
  CHECK(peer.begin(peerConfig).ok());
  f.ticking = false;
  f.chip.reportShutdownForOneShot = shutdownReadback;
  f.tick = 0xFFFFFF00u;
  for (unsigned shot = 0; shot < 2; ++shot) {
    f.start(ReadKind::ONE_SHOT);
    f.frame(4, 0);
    OperationToken peerToken;
    CHECK(peer.startRead(ReadKind::LATEST, 0, 20, peerToken).inProgress());
    const auto beforePeer = f.bus.trace.size();
    CHECK(peer.poll(0, 1).ok() && f.bus.trace.size() == beforePeer + 1);
    CHECK(f.bus.trace.back().address == 0x49 && f.bus.trace.back().tx == std::vector<std::uint8_t>{0});
    OperationResult peerResult;
    CHECK(peer.takeResult(peerToken, peerResult).ok() && peerResult.sample && peerResult.sample->raw == 0x0123);
    CHECK(!peerResult.sample->freshConversion && peerResult.callbackCount == 1);
    if (shot == 0) f.chip.words[1] |= 0x2000;  // A stale event precedes the first trigger.
    const auto residual = shutdownReadback ? 0x0620 : 0x0E20;
    f.frame(1, shot == 0 ? 0x2620 : residual);
    f.frame(-1, 0x0620);
    f.frame(1, 0x0620);
    f.frame(-1, 0x0E20);
    const bool tmp116 = model == Model::TMP116 || model == Model::TMP116N;
    CHECK(f.device.getOperationSnapshot().nextPollAtMs == f.tick + shotWaitMs(model));
    f.tick += shotWaitMs(model) - 1;
    f.waitTurn();
    CHECK(f.device.getOperationSnapshot().nextPollAtMs == f.tick + 1);
    ++f.tick;
    for (unsigned i = 0; i < 7; ++i) CHECK(f.chip.addOneShotConversion(3200));
    CHECK(!(f.chip.words[1] & 0x2000));
    CHECK(f.chip.addOneShotConversion(3200));
    f.frame(1, shutdownReadback ? 0xA620 : 0xAE20);
    CHECK(!f.device.getOperationSnapshot().nextPollAtMs && f.device.getSettingsSnapshot().readyPending);
    f.frame(0, 0x0C80, Err::OK);
    CHECK(!f.device.getSettingsSnapshot().readyPending && !f.device.getOperationSnapshot().nextPollAtMs);
    AlertStatus alerts;
    if (shot == 0) CHECK(f.device.takeAlertEvents(alerts).ok() && alerts.pendingHigh);
    const auto result = f.take(Err::OK, ReadKind::ONE_SHOT, 7);
    if (shot != 0) CHECK(f.device.takeAlertEvents(alerts).ok() && alerts.pendingHigh);
    CHECK(f.device.takeAlertEvents(alerts).ok() && !alerts.pendingHigh);
    CHECK(result.observedFlags == 0xA000 && result.writePossible && result.readClearMask == 0xE000);
    CHECK(result.sample->raw == 0x0C80 && result.sample->freshConversion && result.sample->celsius == 25.0);
    CHECK(result.sample->acquisitionKind == ReadKind::ONE_SHOT && result.sample->observedAtMs == f.tick);
    CHECK(result.sample->offset.state == (tmp116 ? OffsetState::UNAVAILABLE : OffsetState::OBSERVED_UNMANAGED));
    CHECK(result.sample->configTrust == ConfigTrust::VERIFIED && f.device.desiredSettings().mode == Mode::SHUTDOWN);
  }
}

void interruptedTrigger(Model model, bool timeout, bool shutdownReadback) {
  Fixture f{Mode::SHUTDOWN, model};
  f.begin();
  f.chip.reportShutdownForOneShot = shutdownReadback;
  const auto residual = static_cast<std::uint16_t>(shutdownReadback ? 0x0620 : 0x0E20);
  f.prepareShot(0x0620, 500);
  if (timeout) f.expireAfterNextCallback(f.tick + 500);
  f.frame(-1, 0x0E20, timeout ? Err::OPERATION_TIMEOUT : Err::IN_PROGRESS);
  f.onClock = {};
  const auto callbacks = f.bus.trace.size();
  if (!timeout) CHECK(f.device.cancel().is(Err::CANCELLED));
  const auto result = f.take(timeout ? Err::OPERATION_TIMEOUT : Err::CANCELLED, ReadKind::ONE_SHOT, 5);
  CHECK(f.bus.trace.size() == callbacks && result.lastPhysicalStatus && result.lastPhysicalStatus->ok());
  CHECK(result.writePossible && !result.lastRead && f.device.configTrust() == ConfigTrust::VERIFIED);
  CHECK(f.chip.addOneShotConversion(99));  // Abandoned partial block under the old trigger.
  f.trigger(residual);
  for (unsigned i = 0; i < 7; ++i) CHECK(f.chip.addOneShotConversion(3200));
  CHECK(f.chip.words[0] == 0x8000 && !(f.chip.words[1] & 0x2000));
  CHECK(f.chip.addOneShotConversion(3200));
  f.tick += shotWaitMs(model);
  f.frame(1, residual | 0xA000);
  f.frame(0, 0x0C80, Err::OK);
  CHECK(f.take(Err::OK, ReadKind::ONE_SHOT, 7).sample->freshConversion);

  // An acknowledged explicit SD ends the MOD=11 exception even if that job is cancelled.
  f.start(ReadKind::ONE_SHOT);
  f.frame(4, 0);
  f.frame(1, residual);
  f.frame(-1, 0x0620);
  CHECK(f.device.cancel().is(Err::CANCELLED));
  f.take(Err::CANCELLED, ReadKind::ONE_SHOT, 3);
  f.chip.words[1] = 0x0E20;
  f.start(ReadKind::ONE_SHOT);
  f.frame(4, 0);
  f.frame(1, 0x0E20, Err::CONFIG_MISMATCH);
  CHECK(!f.take(Err::CONFIG_MISMATCH, ReadKind::ONE_SHOT, 2).writePossible);
  CHECK(f.device.configTrust() == ConfigTrust::DIRTY);
}

void ambiguousTrigger(Model model) {
  Fixture f{Mode::SHUTDOWN, model};
  f.begin();
  f.prepareShot();
  // The target saw OS even though the adapter reported failure.
  f.bus.script.push_back({Status::Error(Err::I2C_NACK_DATA, "unconfirmed OS"), 0, false, 0x0E20});
  f.frame(-1, 0x0E20, Err::I2C_NACK_DATA);
  const auto failed = f.take(Err::I2C_NACK_DATA, ReadKind::ONE_SHOT, 5);
  CHECK(failed.writePossible && failed.lastPhysicalStatus && failed.lastPhysicalStatus->is(Err::I2C_NACK_DATA));
  CHECK(f.device.getSettingsSnapshot().dirtyReason == DirtyReason::AMBIGUOUS_WRITE);
  CHECK(f.device.desiredSettings().mode == Mode::SHUTDOWN && f.chip.addOneShotConversion(3200));
  CHECK(f.device.startRead(ReadKind::ONE_SHOT, 0, 500, f.token).is(Err::CONFIG_DIRTY));
  CHECK(f.bus.trace.size() == 5);
}

void guardAndPreflight(Model model) {
  {
    Fixture f{Mode::SHUTDOWN, model};
    f.begin();
    f.prepareShot();
    f.bus.script.push_back({Status::Error(Err::I2C_NOT_STARTED, "trigger refused")});
    f.frame(-1, 0x0E20, Err::I2C_NOT_STARTED);
    const auto result = f.take(Err::I2C_NOT_STARTED, ReadKind::ONE_SHOT, 5);
    CHECK(result.writeRefusal && result.writePossible && result.targetAttemptCount() == 4);
    CHECK(f.device.configTrust() == ConfigTrust::VERIFIED && !f.device.healthSnapshot().totalFailures);
  }
  for (const auto drift : {0x0640, 0x0E20, 0xB640}) {
    Fixture f{Mode::SHUTDOWN, model};
    f.begin();
    f.chip.words[1] = static_cast<std::uint16_t>(drift);
    f.start(ReadKind::ONE_SHOT);
    f.frame(4, 0);
    f.frame(1, drift, Err::CONFIG_MISMATCH);
    const auto mismatch = f.take(Err::CONFIG_MISMATCH, ReadKind::ONE_SHOT, 2);
    CHECK(!mismatch.writePossible && mismatch.observedFlags == (drift & 0xE000));
    const auto state = f.device.getSettingsSnapshot();
    CHECK(state.trust == ConfigTrust::DIRTY && state.dirtyReason == DirtyReason::READBACK_MISMATCH);
    CHECK(!state.readyPending && state.affectedFields == static_cast<unsigned>(SettingsField::CONFIG));
    CHECK(f.bus.trace.size() == 2);
  }
  for (const auto raw : {0x8000, 0xC000, 0x4000}) {
    Fixture f{Mode::SHUTDOWN, model};
    f.begin();
    f.chip.words[4] = static_cast<std::uint16_t>(raw);
    f.start(ReadKind::ONE_SHOT, 6);
    if (raw & 0x8000) {
      f.frame(4, raw, Err::EEPROM_UNSAFE);
      CHECK(!f.take(Err::EEPROM_UNSAFE, ReadKind::ONE_SHOT, 1).writePossible);
      f.chip.words[4] = 0;
      CHECK(f.device.startRead(ReadKind::ONE_SHOT, 0, 200, f.token).is(Err::EEPROM_UNSAFE));
      CHECK(f.bus.trace.size() == 1);
    } else {
      f.frame(4, raw);
      ++f.tick;
      f.waitTurn();
      ++f.tick;
      f.frame(4, raw);
      f.tick += 2;
      f.frame(4, raw, Err::OPERATION_TIMEOUT);  // The next safe recheck would be at expiry.
      CHECK(!f.take(Err::OPERATION_TIMEOUT, ReadKind::ONE_SHOT, 3).writePossible);
    }
  }

  Fixture f{Mode::SHUTDOWN, model};
  f.begin();
  f.chip.words[4] = 0x4000;
  f.start(ReadKind::ONE_SHOT);
  f.frame(4, 0x4000);
  CHECK(f.device.getOperationSnapshot().nextPollAtMs == f.tick + 2);
  f.chip.words[4] = 0;
  ++f.tick;
  f.waitTurn();
  ++f.tick;
  f.frame(4, 0);
  f.chip.words[1] = 0xB620;  // CONFIG BUSY revokes the first safe guard.
  f.frame(1, 0xB620);
  CHECK(f.device.configTrust() == ConfigTrust::VERIFIED && !f.device.getSettingsSnapshot().readyPending);
  CHECK(f.chip.words[1] == 0x1620);  // HIGH and READY were acknowledged despite BUSY.
  CHECK(f.device.getOperationSnapshot().nextPollAtMs == f.tick + 2);
  f.chip.words[1] = 0x0620;
  ++f.tick;
  f.waitTurn();
  ++f.tick;
  f.frame(4, 0);
  f.frame(1, 0x0620);
  f.failWrite = true;
  f.frame(-1, 0x0620, Err::I2C_NACK_DATA);
  const auto failed = f.take(Err::I2C_NACK_DATA, ReadKind::ONE_SHOT, 6);
  CHECK(failed.writePossible && failed.readClearMask == 0xE000 && failed.observedFlags == 0xA000);
  CHECK(f.device.getSettingsSnapshot().dirtyReason == DirtyReason::AMBIGUOUS_WRITE);
  CHECK(f.device.startRead(ReadKind::ONE_SHOT, 0, 300, f.token).is(Err::CONFIG_DIRTY));
  AlertStatus alerts;
  CHECK(f.device.takeAlertEvents(alerts).ok() && alerts.pendingHigh);
  CHECK(f.bus.trace.size() == 6);
}

void lateOrFailedObservation(Model model) {
  for (const auto failure : {Err::OPERATION_TIMEOUT, Err::CONFIG_MISMATCH, Err::I2C_SHORT_TRANSFER}) {
    Fixture f{Mode::SHUTDOWN, model};
    f.begin();
    const auto expiry = f.tick + 3000;
    f.trigger();
    f.tick += shotWaitMs(model);
    const auto config = static_cast<std::uint16_t>(failure == Err::CONFIG_MISMATCH ? 0xAE40 : 0xAE20);
    f.chip.words[1] = config;
    if (failure == Err::OPERATION_TIMEOUT) f.expireAfterNextCallback(expiry);
    const bool failedTemp = failure == Err::I2C_SHORT_TRANSFER;
    f.frame(1, config, failedTemp ? Err::IN_PROGRESS : failure);
    f.onClock = {};
    if (failedTemp) {
      f.bus.script.push_back({Status::Error(failure, "lost TEMP byte"), 1, true});
      f.frame(0, 0x8000, failure);
    }
    const auto result = f.take(failure, ReadKind::ONE_SHOT, failedTemp ? 7 : 6);
    CHECK(result.observedFlags == 0xA000 && result.readClearMask == 0xE000);
    if (failedTemp) {
      CHECK(result.possibleReadClearMask == 0x2000 && !result.lastRead);
    } else {
      CHECK(result.lastRead && result.lastRead->raw == config && result.lastPhysicalStatus->ok());
    }
    CHECK(f.device.configTrust() == (failure == Err::CONFIG_MISMATCH ? ConfigTrust::DIRTY : ConfigTrust::VERIFIED));
    CHECK(!f.device.getSettingsSnapshot().readyPending);
    AlertStatus alerts;
    CHECK(f.device.takeAlertEvents(alerts).ok() && alerts.pendingHigh);
    CHECK(f.device.takeAlertEvents(alerts).ok() && !alerts.pendingHigh);
    Sample cached;
    CHECK(f.device.getLastSample(cached).is(Err::MEASUREMENT_NOT_READY));
  }
}

struct ReadFrame {
  int pointer;  // Negative for a CONFIG write, as in Fixture::frame.
  std::uint16_t word;
  unsigned advanceMs = 0;

  std::uint16_t clearMask() const {
    return pointer == 1 ? 0xE000u : pointer == 0 ? 0x2000u : 0u;
  }
};

void interruptRead(Model model, ReadKind kind, const std::vector<ReadFrame>& frames, std::size_t stop, Err outcome) {
  Fixture f{kind == ReadKind::CONTINUOUS_FRESH ? Mode::CONTINUOUS : Mode::SHUTDOWN, model};
  f.config.settings.cycle = Cycle::CODE_0;
  f.config.settings.averaging = Averaging::SAMPLES_1;
  f.tick = 0xFFFFFE00u;
  f.begin();
  f.chip.words[0] = 0x0D00;
  f.start(ReadKind::LATEST);
  f.frame(0, 0x0D00, Err::OK);
  auto previous = f.take(Err::OK, ReadKind::LATEST, 1);
  const auto prior = *previous.sample;
  const auto stale = previous.token;
  f.bus.trace.clear();
  f.chip.words[0] = 0x0C80;
  f.tick = 0xFFFFFFFEu;  // CC is due. A two-tick guard renewal lands at zero.
  const auto expiry = f.tick + 1000;
  const auto before = f.device.healthSnapshot();
  const bool cancelled = outcome == Err::CANCELLED;
  const bool late = outcome == Err::OPERATION_TIMEOUT;
  const bool failure = !cancelled && !late;
  const bool shortRead = outcome == Err::I2C_SHORT_TRANSFER;
  const auto terminal = outcome == Err::IN_PROGRESS ? Err::I2C_ERROR : outcome;
  f.start(kind, 1000);
  bool wrote = false;
  std::uint16_t flags = 0, acknowledged = 0, possibleLoss = 0;
  auto lastTick = f.tick;
  for (std::size_t i = 0; i <= stop; ++i) {
    const auto& frame = frames[i];
    if (i == stop && cancelled) {
      CHECK(f.device.cancel().is(terminal));
      break;
    }
    f.tick += frame.advanceMs;
    if (frame.pointer == 1) {
      // Supply independent comparator, READY and BUSY observations. The
      // preceding driver writes still determine every stable CONFIG field.
      f.chip.words[1] = (f.chip.words[1] & 0x0FFFu) | (frame.word & 0xF000u);
    }
    if (i == stop && failure) {
      TransferOutcome fault;
      if (shortRead) fault.receivedBytes = 1;
      else fault.status = Status::Error(outcome, "injected callback", 71);
      fault.consumeOnFailure = true;
      if (frame.pointer < 0) fault.failedWriteWord = frame.word;
      f.bus.script.push_back(fault);
      possibleLoss = frame.clearMask();
    } else {
      if (i == stop && late) {
        f.tick = expiry - 3;
        f.expireAfterNextCallback(expiry);
      }
      acknowledged |= frame.clearMask();
      if (frame.pointer == 1) flags |= frame.word & 0xE000u;
    }
    f.frame(frame.pointer, frame.word, i == stop ? terminal : Err::IN_PROGRESS);
    const auto& physical = f.bus.trace.back();
    CHECK(physical.result.is(i == stop && failure ? outcome : Err::OK));
    if (i == stop && shortRead) CHECK(physical.rx.size() == 1 && physical.rx[0] == (frame.word >> 8));
    CHECK(physical.timeoutMs == (i == stop && late ? 3u : f.config.i2cTimeoutMs));
    wrote |= frame.pointer < 0;
    lastTick = f.tick;
  }
  f.onClock = {};

  const auto count = cancelled ? stop : stop + 1;
  CHECK(f.device.poll(19, 255).is(terminal));
  CHECK(f.device.takeResult(stale, previous).is(Err::TOKEN_MISMATCH));
  CHECK(previous.token == stale && previous.status.ok() && previous.sample && previous.sample->raw == prior.raw);
  CHECK(f.device.resultPending() && f.device.cancel().is(Err::BUSY));
  Sample cached;
  CHECK(f.device.readLatest(cached).is(Err::BUSY));
  const auto result = f.take(terminal, kind, static_cast<unsigned>(count));
  CHECK(f.device.takeResult(f.token, previous).is(Err::RESULT_NOT_AVAILABLE));
  CHECK(result.targetAttemptCount() == count && !result.writeRefusal);
  CHECK(f.bus.trace.size() == count && result.writePossible == wrote);
  CHECK(result.observedFlags == flags && result.readClearMask == acknowledged);
  CHECK(result.possibleReadClearMask == possibleLoss && result.lastPhysicalStatus.has_value() == (count > 0));
  const auto health = f.device.healthSnapshot();
  CHECK(health.totalSuccess == before.totalSuccess + count - (failure ? 1u : 0u));
  CHECK(health.totalFailures == before.totalFailures + (failure ? 1u : 0u));
  if (failure) {
    const auto detail = shortRead ? 1 : 71;
    CHECK(result.lastPhysicalStatus->is(terminal) && result.lastPhysicalStatus->detail == detail);
    CHECK(result.status.detail == detail && health.lastError.is(terminal) && health.lastError.detail == detail);
    CHECK(health.lastErrorMsValid && health.lastErrorMs == lastTick);
  } else if (count > 0) {
    CHECK(result.lastPhysicalStatus->ok() && health.lastSuccessMsValid && health.lastSuccessMs == lastTick);
  }
  if (late) CHECK(lastTick == expiry);
  const bool completeRead = count > 0 && !failure && frames[count - 1].pointer >= 0;
  CHECK(result.lastRead.has_value() == completeRead);
  if (completeRead) {
    const auto& observed = frames[count - 1];
    CHECK(result.lastRead->pointer == observed.pointer && result.lastRead->raw == observed.word);
    CHECK(result.lastRead->observedAtMs == lastTick && result.lastRead->readClearMask == observed.clearMask());
    CHECK(result.lastRead->identity.model == model && result.lastRead->trust == ConfigTrust::VERIFIED);
    CHECK(result.lastRead->startupReady && result.lastRead->profileGeneration == prior.profileGeneration);
    if (observed.pointer == 1) {
      const auto config = f.device.getSettingsSnapshot().config;
      CHECK(config && config->raw == observed.word && config->timestampValid && config->observedAtMs == lastTick);
    }
  }
  AlertStatus alerts;
  CHECK(f.device.takeAlertEvents(alerts).ok() && alerts.pendingHigh == ((flags & 0x8000) != 0));
  CHECK(alerts.pendingLow == ((flags & 0x4000) != 0) && alerts.possibleLoss == (possibleLoss == 0xE000));
  CHECK(f.device.takeAlertEvents(alerts).ok() && !alerts.pendingLow && !alerts.pendingHigh);
  const bool ambiguous = failure && frames[stop].pointer < 0;
  const auto state = f.device.getSettingsSnapshot();
  CHECK(state.trust == (ambiguous ? ConfigTrust::DIRTY : ConfigTrust::VERIFIED));
  CHECK(state.dirtyReason == (ambiguous ? DirtyReason::AMBIGUOUS_WRITE : DirtyReason::NONE));
  CHECK(state.affectedFields == (ambiguous ? static_cast<unsigned>(SettingsField::CONFIG) : 0u));
  CHECK(!state.readyPending && state.verifiedGeneration == prior.profileGeneration);
  CHECK(f.device.getLastSample(cached).ok() && cached.raw == prior.raw && cached.observedAtMs == prior.observedAtMs);
  CHECK(cached.profileGeneration == prior.profileGeneration && cached.configTrust == prior.configTrust);
  CHECK(f.bus.trace.size() == count);
}

void interruptEveryReadPhase(Model model) {
  const auto sweep = [model](ReadKind kind, const std::vector<ReadFrame>& frames) {
    for (std::size_t i = 0; i < frames.size(); ++i) {
      for (auto outcome : {Err::I2C_NACK, Err::I2C_TIMEOUT, Err::I2C_BUS, Err::IN_PROGRESS,
                           Err::OPERATION_TIMEOUT, Err::CANCELLED}) {
        interruptRead(model, kind, frames, i, outcome);
      }
      if (frames[i].pointer >= 0) interruptRead(model, kind, frames, i, Err::I2C_SHORT_TRANSFER);
    }
  };
  sweep(ReadKind::LATEST, {{0, 0x0C80}});
  // BUSY on CONFIG revokes the first guard. A later LOW/READY and a
  // previous HIGH must survive the renewed guard and the terminal result.
  sweep(ReadKind::CONTINUOUS_FRESH, {{4, 0}, {1, 0xB000}, {4, 0, 2}, {1, 0x6000, 50}, {0, 0x0C80}});
  // Repeat BUSY with stale READY at the SD baseline and after the trigger.
  // Renew only the guard. Neither response authorizes TEMP or another write.
  sweep(ReadKind::ONE_SHOT, {{4, 0}, {1, 0x9400}, {4, 0, 2}, {1, 0x0400}, {-1, 0x0400},
                             {1, 0x3400}, {4, 0, 2}, {1, 0x0400}, {-1, 0x0C00},
                             {1, 0x3C00, 20}, {4, 0, 2}, {1, 0x0C00, 4}, {1, 0x6C00, 6}, {0, 0x0C80}});
}

void missedOneShot(Model model) {
  Fixture f{Mode::SHUTDOWN, model};
  f.begin();
  Sample prior;
  CHECK(f.device.readLatest(prior).ok());
  Device observer;
  CHECK(observer.bind(f.config).ok());
  const auto health = f.device.healthSnapshot();
  f.trigger();
  for (unsigned i = 0; i < 8; ++i) CHECK(f.chip.addOneShotConversion(3200));
  RegisterObservation word;
  CHECK(observer.readRegister(1, word).ok() && word.raw == 0xAE20);
  f.tick += shotWaitMs(model);
  f.frame(1, 0x0E20);
  CHECK(f.device.getOperationSnapshot().nextPollAtMs == f.tick + 6);
  f.tick += 5;
  f.waitTurn();
  ++f.tick;
  f.frame(1, 0x0E20);  // Elapsed time and a new TEMP value cannot replace the lost READY.
  const auto count = f.bus.trace.size();
  f.tick += 3000;
  CHECK(f.device.poll(0, 0).is(Err::OPERATION_TIMEOUT));
  CHECK(f.bus.trace.size() == count);
  const auto missed = f.take(Err::OPERATION_TIMEOUT, ReadKind::ONE_SHOT, 7);
  CHECK(missed.observedFlags == 0 && missed.writePossible && missed.readClearMask == 0xE000);
  CHECK(f.device.healthSnapshot().totalSuccess == health.totalSuccess + 7);
  CHECK(f.device.healthSnapshot().totalFailures == health.totalFailures);
  Sample cached;
  CHECK(f.device.getLastSample(cached).ok() && cached.raw == prior.raw && cached.observedAtMs == prior.observedAtMs);
}

void busyWorkLimit(Model model) {
  Fixture f{Mode::SHUTDOWN, model};
  f.begin();
  f.chip.words[4] = 0x4000;
  f.start(ReadKind::ONE_SHOT);
  CHECK(f.device.poll(0, 0).inProgress() && f.bus.trace.empty());
  for (unsigned count = 1; count <= 256; ++count) {
    const auto status = f.device.poll(0, 255);
    CHECK(status.is(count == 256 ? Err::WORK_LIMIT : Err::IN_PROGRESS));
    CHECK(f.bus.trace.size() == count && f.bus.trace.back().combinedRead && f.bus.trace.back().tx[0] == 4);
    f.tick += 2;
  }
  CHECK(!f.take(Err::WORK_LIMIT, ReadKind::ONE_SHOT, 256).writePossible);
}

void blockingTimeoutBeforeJob(Model model) {
  for (const unsigned expireOn : {2u, 3u}) {
    Fixture f{Mode::CONTINUOUS, model};
    f.begin();
    Sample prior;
    CHECK(f.device.readLatest(prior).ok());
    f.bus.trace.clear();
    f.tick += 20000;
    f.chip.words[1] |= 0xA000;
    f.chip.words[0] = 0x0C80;
    // Let CONFIG return READY on time, then expire either at the next
    // dispatch or at the last clock check before the TEMP transfer.
    f.onClock = [&f, expireOn, seen = 0u]() mutable {
      if (f.bus.trace.size() == 2 && ++seen == expireOn) f.tick += 100;
    };
    Sample out = prior;
    CHECK(f.device.readFreshBlocking(out, 100).is(Err::OPERATION_TIMEOUT));
    f.onClock = {};
    CHECK(out.raw == prior.raw && f.bus.trace.size() == 2);
    CHECK(f.bus.trace[0].tx[0] == 4 && f.bus.trace[1].tx[0] == 1);
    f.tick += 20000;
    f.start(ReadKind::CONTINUOUS_FRESH, 100);
    f.frame(4, 0);
    f.frame(1, 0x0220, Err::OPERATION_TIMEOUT);
    f.take(Err::OPERATION_TIMEOUT, ReadKind::CONTINUOUS_FRESH, 2);
    CHECK(f.device.getLastSample(out).ok() && out.raw == prior.raw && out.observedAtMs == prior.observedAtMs);
    AlertStatus alerts;
    CHECK(f.device.takeAlertEvents(alerts).ok() && alerts.pendingHigh);
    CHECK(f.device.takeAlertEvents(alerts).ok() && !alerts.pendingHigh);
  }
}

void continuousDrift(Model model) {
  for (const auto raw : {0xA240, 0xB240}) {
    for (const bool job : {false, true}) {
      Fixture f{Mode::CONTINUOUS, model};
      f.begin();
      Sample prior;
      CHECK(f.device.readLatest(prior).ok());
      const auto before = f.device.healthSnapshot();
      f.bus.trace.clear();
      f.tick += 2000;
      f.chip.words[0] = 0x0C80;
      f.chip.words[1] = static_cast<std::uint16_t>(raw);  // HIGH + READY, AVG drift, optional BUSY.
      if (job) {
        f.start(ReadKind::CONTINUOUS_FRESH);
        f.frame(4, 0);
        f.frame(1, raw, Err::CONFIG_MISMATCH);
        const auto result = f.take(Err::CONFIG_MISMATCH, ReadKind::CONTINUOUS_FRESH, 2);
        CHECK(result.observedFlags == 0xA000 && result.readClearMask == 0xE000 && !result.writePossible);
        CHECK(result.lastRead && result.lastRead->raw == raw && result.lastRead->trust == ConfigTrust::DIRTY);
      } else {
        auto out = prior;
        CHECK(f.device.tryReadFresh(out).is(Err::CONFIG_MISMATCH));
        CHECK(out.raw == prior.raw && out.observedAtMs == prior.observedAtMs);
      }
      const auto state = f.device.getSettingsSnapshot();
      CHECK(state.trust == ConfigTrust::DIRTY && state.dirtyReason == DirtyReason::READBACK_MISMATCH);
      CHECK(state.config && state.config->raw == raw && !state.readyPending);
      CHECK(f.device.startRead(ReadKind::CONTINUOUS_FRESH, 0, 100, f.token).is(Err::CONFIG_DIRTY));
      AlertStatus events;
      CHECK(f.device.takeAlertEvents(events).ok() && events.pendingHigh && events.mixedOrUnknown);
      CHECK(f.device.takeAlertEvents(events).ok() && !events.pendingHigh);
      Sample cached;
      CHECK(f.device.getLastSample(cached).ok());
      CHECK(cached.raw == prior.raw && cached.observedAtMs == prior.observedAtMs);
      const auto after = f.device.healthSnapshot();
      CHECK(after.totalSuccess == before.totalSuccess + 2 && after.totalFailures == before.totalFailures);
      CHECK(f.bus.trace.size() == 2 && f.bus.trace[0].combinedRead && f.bus.trace[1].combinedRead);
      CHECK(f.bus.trace[0].tx[0] == 4 && f.bus.trace[1].tx[0] == 1);
    }
  }
}

void recoverAfterOutsideAccess(Model model) {
  Fixture f{Mode::CONTINUOUS, model};
  f.config.settings.cycle = Cycle::CODE_0;
  f.config.settings.averaging = Averaging::SAMPLES_1;
  f.begin();
  CHECK(f.device.startRead(ReadKind::ONE_SHOT, 0, 100, f.token).is(Err::INVALID_CONFIG));
  CHECK(f.bus.trace.empty());
  const auto original = f.device.getSettingsSnapshot().verifiedGeneration;
  Device observer;
  CHECK(observer.bind(f.config).ok());
  CHECK(f.chip.addContinuousConversion(3200));
  f.tick += 50;
  f.start(ReadKind::CONTINUOUS_FRESH);
  f.frame(4, 0);
  f.frame(1, 0xA000);
  CHECK(!f.device.getOperationSnapshot().nextPollAtMs && f.device.getSettingsSnapshot().readyPending);
  RegisterObservation word;
  CHECK(observer.readRegister(0, word).ok() && word.raw == 0x0C80);
  const auto count = f.bus.trace.size();
  CHECK(f.device.cancel().is(Err::CANCELLED));
  const auto abandoned = f.take(Err::CANCELLED, ReadKind::CONTINUOUS_FRESH, 2);
  CHECK(!f.device.getSettingsSnapshot().readyPending);
  CHECK(abandoned.observedFlags == 0xA000);
  CHECK(f.device.invalidateDeviceState().ok());
  CHECK(f.device.startRead(ReadKind::CONTINUOUS_FRESH, 0, 100, f.token).is(Err::NOT_INITIALIZED));
  CHECK(f.device.startRead(ReadKind::ONE_SHOT, 0, 100, f.token).is(Err::NOT_INITIALIZED));
  CHECK(f.bus.trace.size() == count);

  f.ticking = true;
  CHECK(f.device.recover().ok());
  f.ticking = false;
  const auto recovered = f.device.getSettingsSnapshot().verifiedGeneration;
  CHECK(recovered != original);
  f.tick += 50;
  f.start(ReadKind::CONTINUOUS_FRESH, 10);
  f.frame(4, 0);
  f.frame(1, 0, Err::OPERATION_TIMEOUT);
  f.take(Err::OPERATION_TIMEOUT, ReadKind::CONTINUOUS_FRESH, 2);
  CHECK(f.chip.addContinuousConversion(3200));
  f.tick += 50;
  f.start(ReadKind::CONTINUOUS_FRESH);
  f.frame(4, 0);
  f.frame(1, 0xA000);
  f.frame(0, 0x0C80, Err::OK);
  const auto result = f.take(Err::OK, ReadKind::CONTINUOUS_FRESH, 3);
  CHECK(result.sample->freshConversion && result.sample->profileGeneration == recovered);
}

void firstContinuousCheck(Model model) {
  Fixture f{Mode::CONTINUOUS, model};
  // Capture the actual mode-write completion, before final verification.
  std::optional<std::uint32_t> entry;
  f.onClock = [&] {
    if (entry || f.bus.trace.empty()) return;
    const auto& last = f.bus.trace.back();
    if (!last.combinedRead && last.tx[0] == 1 && last.tx[1] == 2) entry = f.tick;
  };
  f.begin();
  f.onClock = {};
  const auto verified = f.device.getSettingsSnapshot().verifiedAtMs;
  CHECK(entry && verified && *entry < *verified);
  const bool tmp116 = model == Model::TMP116 || model == Model::TMP116N;
  const auto due = *entry + (tmp116 ? 147u : 151u);  // Eight conversions, 10 ms slack and one tick.
  f.start(ReadKind::CONTINUOUS_FRESH, due - f.tick);
  f.frame(4, 0, Err::OPERATION_TIMEOUT);  // Equality excludes CONFIG. The first check remains due.
  f.take(Err::OPERATION_TIMEOUT, ReadKind::CONTINUOUS_FRESH, 1);
  f.start(ReadKind::CONTINUOUS_FRESH);
  f.frame(4, 0);
  CHECK(f.device.getOperationSnapshot().nextPollAtMs == due);
  f.tick = due - 1;
  f.waitTurn();
  ++f.tick;
  f.chip.words[0] = 3200;  // Elapsed time and a different TEMP cannot establish READY.
  f.frame(1, 0x0220);
  CHECK(!f.device.getSettingsSnapshot().readyPending);
  CHECK(f.device.getOperationSnapshot().nextPollAtMs == due + 1001);
  CHECK(f.device.cancel().is(Err::CANCELLED));
  CHECK(!f.take(Err::CANCELLED, ReadKind::CONTINUOUS_FRESH, 2).sample);
  f.start(ReadKind::CONTINUOUS_FRESH);
  f.frame(4, 0);
  CHECK(f.device.getOperationSnapshot().nextPollAtMs == due + 1001);
  f.tick += 1001;
  f.chip.words[1] |= 0x2000;
  f.frame(1, 0x2220);
  f.frame(0, 3200, Err::OK);
  CHECK(f.take(Err::OK, ReadKind::CONTINUOUS_FRESH, 3).sample->freshConversion);

  // The verification CONFIG can itself acknowledge the first block.
  f.bus.trace.clear();
  f.onClock = [&] {
    if (f.bus.trace.empty()) return;
    const auto& last = f.bus.trace.back();
    if (!last.combinedRead && last.tx[0] == 1 && last.tx[1] == 2) f.chip.words[1] |= 0x2000;
  };
  f.ticking = true;
  CHECK(f.device.recover().ok());
  f.ticking = false;
  f.onClock = {};
  const auto replay = f.device.getSettingsSnapshot();
  CHECK(replay.config && replay.config->dataReady && !replay.readyPending);
  f.start(ReadKind::CONTINUOUS_FRESH);
  f.frame(4, 0);
  CHECK(f.device.getOperationSnapshot().nextPollAtMs == replay.config->observedAtMs + 1001);
  CHECK(f.device.cancel().is(Err::CANCELLED));
  f.take(Err::CANCELLED, ReadKind::CONTINUOUS_FRESH, 1);

  // Adoption only supplies the observed CONFIG boundary, with no phase information.
  f.ticking = true;
  CHECK(f.device.invalidateDeviceState().ok());
  CHECK(f.device.adopt(f.config.settings).ok());
  f.ticking = false;
  const auto boundary = f.device.getSettingsSnapshot().config->observedAtMs;
  f.start(ReadKind::CONTINUOUS_FRESH);
  f.frame(4, 0);
  CHECK(f.device.getOperationSnapshot().nextPollAtMs == boundary + 1001);
  CHECK(f.device.cancel().is(Err::CANCELLED));
  f.take(Err::CANCELLED, ReadKind::CONTINUOUS_FRESH, 1);
}

void retainedContinuousReady(Model model) {
  Fixture f{Mode::CONTINUOUS, model};
  f.begin();
  // Verification consumes the device flag. Its CONFIG tick, not the end
  // of the multiword scan, determines when another block is worth checking.
  f.tick += 500;
  const auto readyAt = f.tick;
  f.chip.words[0] = 3200;
  f.chip.words[1] |= 0x2000;
  f.ticking = true;
  CHECK(f.device.verifyConfiguration().ok());
  f.ticking = false;
  const auto verified = f.device.getSettingsSnapshot();
  CHECK(verified.readyPending && verified.config && verified.config->observedAtMs == readyAt);
  CHECK(verified.verifiedAtMs && *verified.verifiedAtMs > readyAt);
  f.start(ReadKind::CONTINUOUS_FRESH);
  f.frame(4, 0);
  f.frame(0, 3200, Err::OK);
  CHECK(f.take(Err::OK, ReadKind::CONTINUOUS_FRESH, 2).readyAtAdmission);

  f.start(ReadKind::CONTINUOUS_FRESH);
  f.frame(4, 0);
  CHECK(f.device.getOperationSnapshot().nextPollAtMs == readyAt + 1001);
  f.tick = readyAt + 1000;
  f.waitTurn();
  ++f.tick;
  f.frame(1, 0x0220);
  CHECK(!f.device.getSettingsSnapshot().readyPending);
  CHECK(f.device.cancel().is(Err::CANCELLED));
  f.take(Err::CANCELLED, ReadKind::CONTINUOUS_FRESH, 2);
}

void continuousEvidence(Model model) {
  Fixture f{Mode::CONTINUOUS, model};
  f.config.settings.cycle = Cycle::CODE_0;
  f.config.settings.averaging = Averaging::SAMPLES_1;
  f.begin();
  // A failed destructive CONFIG read loses the baseline. The first subsequent
  // READY establishes a boundary only, even when it also carries a HIGH event.
  f.bus.script.push_back({Status::Error(Err::I2C_SHORT_TRANSFER, "lost CONFIG byte"), 1, true});
  ConfigurationObservation observation;
  CHECK(f.device.readConfiguration(observation).is(Err::I2C_SHORT_TRANSFER));
  CHECK(f.chip.addContinuousConversion(3200));
  f.start(ReadKind::CONTINUOUS_FRESH);
  f.frame(4, 0);
  f.frame(1, 0xA000);
  CHECK(f.device.getOperationSnapshot().nextPollAtMs == f.tick + 17);
  CHECK(!f.device.getSettingsSnapshot().readyPending);
  ++f.tick;
  f.waitTurn();
  f.tick += 50;
  f.frame(1, 0);
  CHECK(f.device.getOperationSnapshot().nextPollAtMs == f.tick + 17);
  CHECK(f.chip.addContinuousConversion(3200));
  f.tick += 50;
  f.frame(1, 0xA000);
  CHECK(!f.device.getOperationSnapshot().nextPollAtMs && f.device.getSettingsSnapshot().readyPending);
  f.frame(0, 0x0C80, Err::OK);
  const auto first = f.take(Err::OK, ReadKind::CONTINUOUS_FRESH, 5);
  CHECK(first.sample->freshConversion && first.sample->acquisitionKind == ReadKind::CONTINUOUS_FRESH);
  const auto oldGeneration = first.sample->profileGeneration;
  f.start(ReadKind::CONTINUOUS_FRESH, 3);
  f.frame(4, 0, Err::OPERATION_TIMEOUT);  // Next nominal period falls beyond the deadline.
  CHECK(!f.take(Err::OPERATION_TIMEOUT, ReadKind::CONTINUOUS_FRESH, 1).writePossible);

  // A limit/profile change establishes a new baseline. A read from a different
  // owner can consume the only READY. The unchanged TEMP cannot stand in for it.
  f.ticking = true;
  CHECK(f.device.setLimits({-1000, 3000}).ok());
  f.ticking = false;
  const auto generation = f.device.getSettingsSnapshot().verifiedGeneration;
  CHECK(generation != oldGeneration);
  CHECK(f.chip.addContinuousConversion(3200));
  Device observer;
  CHECK(observer.bind(f.config).ok());
  RegisterObservation word;
  CHECK(observer.readRegister(0, word).ok() && word.raw == 0x0C80);
  f.tick += 50;
  f.start(ReadKind::CONTINUOUS_FRESH, 10);
  f.frame(4, 0);
  f.frame(1, 0x8000, Err::OPERATION_TIMEOUT);
  f.take(Err::OPERATION_TIMEOUT, ReadKind::CONTINUOUS_FRESH, 2);
  Sample cached;
  CHECK(f.device.getLastSample(cached).ok() && cached.profileGeneration == oldGeneration);
  const bool hasOffset = model != Model::TMP116 && model != Model::TMP116N;
  if (hasOffset) {
    f.ticking = true;
    CHECK(f.device.setTemperatureOffset(0.5).ok());
    f.ticking = false;
    CHECK(f.device.getLastSample(cached).ok() && cached.profileGeneration == oldGeneration);
    CHECK(cached.offset.state == OffsetState::OBSERVED_UNMANAGED && cached.offset.counts == 0);
  }
  CHECK(f.chip.addContinuousConversion(3200));
  f.tick += 50;
  f.start(ReadKind::CONTINUOUS_FRESH);
  const auto before = f.bus.trace.size();
  CHECK(f.device.poll(0, 255).ok() && f.bus.trace.size() == before + 3);
  const auto current = f.take(Err::OK, ReadKind::CONTINUOUS_FRESH, 3);
  CHECK(current.sample->profileGeneration == f.device.getSettingsSnapshot().verifiedGeneration);
  CHECK(current.sample->profileGeneration != oldGeneration && current.sample->freshConversion);
  CHECK(current.sample->raw == (hasOffset ? 0x0CC0 : 0x0C80));
  CHECK(current.sample->offset.state == (hasOffset ? OffsetState::VERIFIED_MANAGED : OffsetState::UNAVAILABLE));
  if (hasOffset) CHECK(current.sample->offset.countsValid && current.sample->offset.counts == 64);
  CHECK(f.device.invalidateDeviceState().ok());
  const auto count = f.bus.trace.size();
  CHECK(f.device.startRead(ReadKind::CONTINUOUS_FRESH, 0, 100, f.token).is(Err::NOT_INITIALIZED));
  CHECK(f.bus.trace.size() == count);
}

}  // namespace

int main() {
  for (const auto model : models) {
    expiryBeforeTempCallback(model);
    dirtyLatestDeadlines(model);
    continuousDrift(model);
    continuousEvidence(model);
    firstContinuousCheck(model);
    retainedContinuousReady(model);
    guardAndPreflight(model);
    missedOneShot(model);
    for (const bool shutdownReadback : {false, true}) {
      sharedBusShots(model, shutdownReadback);
      for (const bool timeout : {false, true}) interruptedTrigger(model, timeout, shutdownReadback);
    }
    ambiguousTrigger(model);
    interruptEveryReadPhase(model);
    busyWorkLimit(model);
    blockingTimeoutBeforeJob(model);
    recoverAfterOutsideAccess(model);
    lateOrFailedObservation(model);
  }
}
