#include "TMP11x/TMP11x.h"
#include "support/FakeTmp11xDevice.h"

#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <vector>

namespace {

using namespace ::TMP11x;
using namespace ::TMP11x::test;

#define CHECK(condition) do { if (!(condition)) { \
  std::fprintf(stderr, "%s:%d: %s\n", __func__, __LINE__, #condition); \
  std::exit(EXIT_FAILURE); \
} } while (false)

struct Fixture {
  ::TMP11x::TMP11x device;
  FakeTmp11xDevice chip;
  FakeTmp11xBus bus;
  Config binding;
  std::uint32_t tick = 0;
  std::size_t expireAt = 0;
  bool manual = false;
  bool renew = false;
  bool unlock = false;

  explicit Fixture(Model model) : chip(model) {
    binding.model = model;
    binding.i2cAddress = 0x49;
    binding.i2cUser = &bus;
    binding.i2cWrite = FakeTmp11xBus::write;
    binding.i2cWriteRead = FakeTmp11xBus::writeRead;
    binding.timeUser = this;
    binding.nowMs = [](void* user) {
      auto& f = *static_cast<Fixture*>(user);
      const auto count = f.bus.trace.size();
      if (f.expireAt && count == f.expireAt) f.tick = 1000;
      if (f.renew && count == 3) {
        f.chip.words[4] = f.unlock ? 0x8000 : 0x4000;
        f.chip.words[1] = 0x0820;  // A different, BUSY-clear MOD=10 word.
      }
      if (f.renew && count == 4) f.chip.words[4] = 0;
      return f.manual ? f.tick : f.tick++;
    };
    chip.words[15] = model == Model::TMP116 || model == Model::TMP116N ? 0x1116 : 0x3117;
    chip.words[1] = 0xEDAD;  // HIGH, LOW, READY, MOD=11 and bit zero set.
    CHECK(bus.attach(0x49, chip));
    CHECK(device.bind(binding).ok());
  }

  void trace(std::initializer_list<std::uint8_t> reads, std::vector<std::uint8_t> command = {}) const {
    CHECK(bus.trace.size() == reads.size() + !command.empty());
    std::size_t index = 0;
    for (auto pointer : reads) {
      const auto& frame = bus.trace[index++];
      CHECK(frame.combinedRead && frame.address == 0x49 && frame.rxLen == 2);
      CHECK(frame.tx.size() == 1 && frame.tx[0] == pointer);
    }
    if (!command.empty()) {
      const auto& frame = bus.trace.back();
      CHECK(!frame.combinedRead && frame.address == 0x49 && !frame.rxLen && frame.tx == command);
    }
  }

  void checkWait() {
    bus.trace.clear();
    manual = true;
    OperationToken token;
    CHECK(device.startRecover(0, 100, token).inProgress());
    ++tick;  // Two ticks since command completion.
    CHECK(device.poll(0, 1).inProgress());
    trace({});
    ++tick;
    CHECK(device.poll(0, 1).inProgress());
    trace({15});
  }
};

void admission(Model model) {
  Fixture f(model);
  ResetEvidence evidence{};
  evidence.acknowledged = true;
  OperationToken token;
  CHECK(f.device.startInitialize(0, 100, token).inProgress());
  CHECK(f.device.resetUnverified(evidence).is(Err::BUSY));
  CHECK(!evidence.acknowledged && !evidence.identityAtMs);
  CHECK(f.device.cancel().is(Err::CANCELLED));
  CHECK(f.device.resetUnverified().is(Err::BUSY));
  OperationResult result;
  CHECK(f.device.takeResult(token, result).ok());
  if (model == Model::TMP116 || model == Model::TMP116N) {
    CHECK(f.device.resetUnverified().is(Err::UNSUPPORTED));
    f.trace({});
    return;
  }
  CHECK(f.device.reset().is(Err::NOT_INITIALIZED));
  f.binding.nowMs = nullptr;
  CHECK(f.device.bind(f.binding).ok());
  CHECK(f.device.resetUnverified().is(Err::CLOCK_REQUIRED));
  f.trace({});

  Fixture verified(model);
  CHECK(verified.device.recover().ok());
  verified.bus.trace.clear();
  CHECK(verified.device.resetUnverified().is(Err::INVALID_CONFIG));
  verified.trace({});
  verified.chip.words[1] ^= 0x0040;
  CHECK(verified.device.verifyConfiguration().is(Err::CONFIG_MISMATCH));
  verified.bus.trace.clear();
  CHECK(verified.device.resetUnverified().is(Err::CONFIG_DIRTY));
  verified.trace({});
}

void command(Model model) {
  for (auto outcome : {Err::OK, Err::I2C_NACK_DATA, Err::OPERATION_TIMEOUT}) {
    Fixture f(model);
    if (outcome == Err::I2C_NACK_DATA) {
      f.bus.script.resize(4);
      auto& write = f.bus.script.back();
      write.status = Status::Error(outcome, "ambiguous reset");
      write.addressedResetWords = f.chip.words;
      (*write.addressedResetWords)[1] = 0;
    }
    if (outcome == Err::OPERATION_TIMEOUT) f.expireAt = 4;
    ResetEvidence evidence{};
    CHECK(f.device.resetUnverified(evidence).is(outcome));
    CHECK(evidence.identityAtMs && evidence.lock && evidence.lock->raw == 0);
    CHECK(*evidence.lock->observedAtMs >= *evidence.identityAtMs + 4);
    CHECK(evidence.guardReads == 1 && evidence.configReads == 1 && !evidence.failedRead);
    CHECK(evidence.config && evidence.config->raw == 0xEDAD && evidence.observedFlags == 0xE000);
    CHECK(evidence.commandWord == 0x05AE && evidence.completedAtMs);
    CHECK(evidence.acknowledged == (outcome != Err::I2C_NACK_DATA));
    f.trace({15, 4, 1}, {1, 0x05, 0xAE});
    if (outcome == Err::I2C_NACK_DATA) CHECK(f.chip.words[1] == 0);
    const auto snapshot = f.device.getSettingsSnapshot();
    CHECK(!f.device.isInitialized() && snapshot.trust == ConfigTrust::UNKNOWN && !snapshot.config);
    CHECK(!snapshot.verifiedGeneration && snapshot.desired.mode == f.binding.settings.mode);
    const auto alerts = f.device.getAlertStatus();
    CHECK(alerts.pendingHigh && alerts.pendingLow && alerts.mixedOrUnknown && alerts.possibleLoss);
    CHECK(alerts.firstEvent && alerts.firstEvent->source == ConfigReadSource::RESET_PREFLIGHT);
    CHECK(alerts.readClearMask == 0xE000);
    f.checkWait();
  }
}

void repeatReset(Model model) {
  Fixture f(model);
  CHECK(f.device.resetUnverified().ok());
  f.bus.trace.clear();
  f.tick = 0;
  f.binding.operationTimeoutMs = 3;
  CHECK(f.device.bind(f.binding).ok());
  CHECK(f.device.resetUnverified().is(Err::OPERATION_TIMEOUT));
  f.trace({});  // A new clock epoch requires the full rounded interval before ID.

  f.chip.words[15] = 0x1116;
  f.tick = 2;
  CHECK(f.device.resetUnverified().is(Err::IDENTITY_MISMATCH));
  f.trace({15});  // Reuse the origin from the first refusal.
}

void guards(Model model) {
  Fixture wrong(model);
  wrong.chip.words[15] = 0x1116;
  CHECK(wrong.device.resetUnverified().is(Err::IDENTITY_MISMATCH));
  wrong.trace({15});

  Fixture startup(model);
  startup.binding.operationTimeoutMs = 5;  // ID at tick 2, first safe guard at tick 6.
  CHECK(startup.device.bind(startup.binding).ok());
  CHECK(startup.device.resetUnverified().is(Err::OPERATION_TIMEOUT));
  startup.trace({15});

  Fixture unsafe(model);
  unsafe.chip.words[4] = 0x8000;
  CHECK(unsafe.device.resetUnverified().is(Err::EEPROM_UNSAFE));
  unsafe.chip.words[4] = 0;
  CHECK(unsafe.device.resetUnverified().is(Err::EEPROM_UNSAFE));
  unsafe.trace({15, 4});

  for (bool unlock : {false, true}) {
    Fixture busy(model);
    ResetEvidence evidence{};
    busy.renew = true;
    busy.unlock = unlock;
    busy.chip.words[1] |= 0x1000;
    if (unlock) {
      CHECK(busy.device.resetUnverified(evidence).is(Err::EEPROM_UNSAFE));
      CHECK(evidence.guardReads == 2 && evidence.lock->unlocked() && !evidence.commandWord);
      CHECK(evidence.configReads == 1 && evidence.config->eepromBusy);
      busy.trace({15, 4, 1, 4});
    } else {
      CHECK(busy.device.resetUnverified(evidence).ok());
      CHECK(evidence.guardReads == 3 && evidence.lock->raw == 0 && evidence.commandWord == 0x22);
      CHECK(evidence.configReads == 2 && evidence.config->raw == 0x0820);
      busy.trace({15, 4, 1, 4, 4, 1}, {1, 0, 0x22});
    }
    CHECK(busy.device.getAlertStatus().pendingHigh && evidence.observedFlags == 0xE000);
  }
}

void interrupted(Model model) {
  for (std::size_t step = 1; step <= 3; ++step) {
    for (bool late : {false, true}) {
      Fixture f(model);
      if (late) {
        f.expireAt = step;
      } else {
        f.bus.script.resize(step);
        f.bus.script.back().status = Status::Error(Err::I2C_NACK_DATA, "preflight");
        f.bus.script.back().consumeOnFailure = true;
      }
      ResetEvidence evidence{};
      CHECK(f.device.resetUnverified(evidence).is(late ? Err::OPERATION_TIMEOUT : Err::I2C_NACK_DATA));
      CHECK(!evidence.commandWord && !evidence.completedAtMs && !evidence.acknowledged);
      CHECK(evidence.identityAtMs.has_value() == (step > 1 || late));
      CHECK(evidence.guardReads == (step == 3 || (late && step == 2)));
      CHECK(evidence.configReads == (step == 3 && late));
      if (late) CHECK(!evidence.failedRead);
      else CHECK(evidence.failedRead == (step == 1 ? 15 : step == 2 ? 4 : 1));
      if (step == 1) f.trace({15});
      if (step == 2) f.trace({15, 4});
      if (step == 3) {
        f.trace({15, 4, 1});
        CHECK(f.device.getAlertStatus().possibleLoss == !late);
        CHECK(f.device.getAlertStatus().pendingHigh == late);
      }
      CHECK(f.device.getSettingsSnapshot().trust == ConfigTrust::UNKNOWN);
    }
  }
}

}  // namespace

int main() {
  ::TMP11x::TMP11x unbound;
  CHECK(unbound.resetUnverified().is(Err::NOT_BOUND));
  for (auto model : {Model::TMP116, Model::TMP116N, Model::TMP117, Model::TMP117M, Model::TMP117N, Model::TMP119}) {
    admission(model);
    if (model == Model::TMP116 || model == Model::TMP116N) continue;
    command(model);
    repeatReset(model);
    guards(model);
    interrupted(model);
  }
}
