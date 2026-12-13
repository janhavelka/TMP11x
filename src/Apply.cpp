#include "Apply.h"

#include "DeviceEvidence.h"
#include "Identity.h"
#include "Operations.h"
#include "TMP11x/CommandTable.h"
#include "TMP11x/Configuration.h"
#include "TMP11x/Temperature.h"

namespace TMP11x::detail {
namespace {

constexpr auto pending = Status::Error(Err::IN_PROGRESS, "Apply pending");
constexpr auto unsafe = Status::Error(Err::EEPROM_UNSAFE, "Observed unlocked EEPROM");

}  // namespace

Status Apply::start() {
  if (_started) return _status;
  _started = true;
  if (!_device.isBound()) return _status = Status::Error(Err::NOT_BOUND, "No sensor binding");
  const auto& binding = _device._config;
  _status = validateSettings(binding.model, _candidate);
  if (!_status.ok()) return _status;
  _status = OperationBudget::validateTiming(binding);
  if (!_status.ok()) return _status;
  if (_device._eepromUnsafe) return _status = unsafe;

  _budget.start(binding, binding.operationTimeoutMs);
  ApplySteps{_device, _state, _candidate, _budget, _adoption}.prepare(_replayingTarget);
  return _status = pending;
}

void ApplySteps::prepare(bool replayingTarget) {
  if (replayingTarget) device._live.shot = TMP11x::ShotState::UNKNOWN;
  if (adoption) state.afterGuard = Phase::ADOPT_CONFIG;
  state.replayingTarget = replayingTarget;
  state.shutdown = candidate;
  state.shutdown.mode = Mode::SHUTDOWN;
  auto& reset = device._pendingReset;
  if (reset && reset->address == device._config.i2cAddress) {
    if (!reset->originMs) reset->originMs = budget.previousMs;
    state.phase = Phase::RESET_WAIT;
  }
}

Status ApplySteps::admitJob(TMP11x& device, OperationKind kind, const Config& config,
                            std::uint32_t timeoutMs, OperationToken& token, ReloadEvidence reload) {
  const auto status = Operations{device}.admit(kind, ReadKind::LATEST, config, timeoutMs, dispatchJob, token);
  if (status.inProgress()) {
    if (kind == OperationKind::ADOPT) {
      device._job.result.adoption.emplace();
      device._job.apply.reload = reload;
    }
    forJob(device).prepare(kind == OperationKind::INITIALIZE || kind == OperationKind::RECOVER);
  }
  return status;
}

ApplySteps ApplySteps::forJob(TMP11x& device) noexcept {
  auto& job = device._job;
  return {device, job.apply, job.staged, job.budget, job.result.adoption ? &*job.result.adoption : nullptr};
}

Status ApplySteps::dispatchJob(TMP11x& device, std::uint32_t) {
  return forJob(device).dispatch();
}

Status Apply::run() {
  auto status = start();
  while (status.inProgress()) status = step();
  return status;
}

Status Apply::step() {
  if (!_status.inProgress()) return _status;
  const auto& binding = _device._config;
  ApplySteps steps{_device, _state, _candidate, _budget, _adoption};
  _status = _budget.beforeDispatch(binding.nowMs(binding.timeUser));
  if (_status.ok()) {
    _status = steps.dispatch();
    if (_status.ok() || _status.inProgress()) {
      _budget.advance(binding.nowMs(binding.timeUser));
      if (!_budget.remainingMs) _status = OperationBudget::timeout;
    }
    _status = _budget.afterDispatch(_status);
  }
  if (!_status.inProgress()) steps.finish(_status);
  return _status;
}

void ApplySteps::finish(Status status) noexcept {
  auto& live = device._live;
  if (!status.ok()) {
    live.dirtyReason = live.unresolvedDirtyReason();
    return;
  }
  // The matching CONFIG is already recorded. Only timely terminal
  // success can use it as the baseline for a new verified generation.
  if (adoption) {
    live.continuousEntryMs.reset();
    device._config.settings = candidate;
    adoption->liveMatch = true;
    adoption->comparedDefaultsMatch = state.reload == ReloadEvidence::SAME_TARGET_UNCHANGED;
  }
  ++live.profileGeneration;
  live.baselineMs = live.config->observedAtMs;
  live.verifiedAtMs = live.baselineMs;
  live.shot = live.config->mode == ObservedMode::SHUTDOWN ? TMP11x::ShotState::QUIESCENT
                                                         : TMP11x::ShotState::UNKNOWN;
  live.readyHistoryUncertain = false;
  live.readyPending = false;
  live.trust = ConfigTrust::VERIFIED;
  live.dirtyReason = DirtyReason::NONE;
  live.affectedFields = 0;
  live.initialized = true;
}

Status ApplySteps::readIdentityStep() {
  if (device._pendingReset && device._pendingReset->address == device._config.i2cAddress) {
    device._pendingReset.reset();  // The wait for this address elapsed before dispatch.
  }
  const auto result = detail::readIdentity(RegisterTransport::tracked(device), device._identity, budget.remainingMs);
  if (result.status.is(Err::IDENTITY_MISMATCH)) device.clearLiveState();
  const auto status = budget.finishTransfer(result.transfer);
  if (adoption && (!status.ok() || !result.status.ok())) adoption->failedPointer = command::deviceId;
  if (!status.ok()) return status;
  if (!result.status.ok()) return result.status;

  state.phase = Phase::GUARD;
  // Until the operation-local wait elapses, the instance holds no proof.
  return device._live.startupReady ? pending : budget.waitForUs(startupWaitUs);
}

Status ApplySteps::readGuard() {
  device._live.startupReady = true;  // step() has completed any required FIRST_ACK wait.
  const auto status = DeviceEvidence{device}.readTimedGuard(budget);
  if (adoption && !status.ok() && !status.inProgress()) adoption->failedPointer = command::eepromUnlock;
  if (!status.ok()) return status;
  state.lockedIdle = true;
  state.phase = state.afterGuard;
  return pending;
}

Status ApplySteps::readAdoptionWord(std::uint8_t pointer) {
  std::uint16_t raw = 0;
  const auto transfer = readWord(RegisterTransport::tracked(device), pointer, raw, budget.remainingMs);
  const auto status = budget.finishTransfer(transfer);
  // Record physical effects without comparing against the bound target. Candidate
  // mismatch has no authority to mark any of its fields dirty.
  const auto observed = DeviceEvidence{device}.observeRegister(
      pointer, raw, transfer, nullptr, ConfigReadSource::ADOPTION, status.ok());
  const auto& live = device._live;
  if (observed.ok()) {
    if (pointer == command::config) {
      adoption->config = live.config;
      adoption->observedFlags |= raw & (command::highFlag | command::lowFlag | command::dataReady);
    } else if (pointer == command::highLimit) adoption->high = live.high;
    else if (pointer == command::lowLimit) adoption->low = live.low;
    else adoption->offset = live.offset;
  } else if (pointer == command::config && transfer.attempted) {
    adoption->possibleLoss = true;
  }
  if (!status.ok() || !observed.ok()) {
    adoption->failedPointer = pointer;
    return status.ok() ? observed : status;
  }
  if (pointer == command::config && (raw & command::configBusy)) {
    state.lockedIdle = false;
    state.phase = Phase::GUARD;
    const auto wait = budget.waitForUs(1000);
    if (!wait.inProgress()) adoption->failedPointer = pointer;
    return wait;
  }
  if (pointer != command::offset || candidate.managedOffsetCounts) {
    const auto match = compareExpectedRegister(device._config.model, candidate, pointer, raw);
    if (!match.ok()) {
      adoption->failedPointer = pointer;
      return match;
    }
  }
  if (pointer == command::config) state.phase = Phase::ADOPT_HIGH;
  else if (pointer == command::highLimit) state.phase = Phase::ADOPT_LOW;
  else if (pointer == command::lowLimit &&
           command::accessFor(device._config.model, command::offset) == command::Access::GUARDED_OFFSET) {
    state.phase = Phase::ADOPT_OFFSET;
  } else return Status::Ok();
  return pending;
}

Status ApplySteps::readConfig() {
  std::uint16_t raw = 0;
  const auto result = readWord(RegisterTransport::tracked(device), command::config, raw, budget.remainingMs);
  const auto status = budget.finishTransfer(result);
  auto& live = device._live;
  // Preflight can observe any startup profile. Once an owned write was
  // attempted, every CONFIG read compares against that phase's target.
  const SensorSettings* expected = nullptr;
  if (state.phase == Phase::FINAL_CONFIG) expected = &candidate;
  else if (state.phase != Phase::CURRENT_CONFIG) expected = &state.shutdown;
  else if (live.initialized) expected = &device._config.settings;
  const auto match = DeviceEvidence{device}.observeRegister(command::config, raw, result, expected,
                                                            ConfigReadSource::APPLY, status.ok());
  if (result.status.ok() && (raw & command::configBusy)) state.lockedIdle = false;
  if (!status.ok()) return status;
  // Explicit begin/recover repairs the existing target in this operation.
  // Its initial reads establish the starting values, even after drift.
  if (!match.ok() && !(state.replayingTarget && state.phase == Phase::CURRENT_CONFIG)) return match;
  if (!state.lockedIdle) {
    state.afterGuard = state.phase;
    state.phase = Phase::GUARD;
    return budget.waitForUs(1000);
  }

  switch (state.phase) {
    case Phase::CURRENT_CONFIG: state.phase = Phase::CURRENT_LOW; break;
    case Phase::VERIFY_SHUTDOWN: state.phase = Phase::WRITE_FIRST_LIMIT; break;
    case Phase::BASELINE: state.phase = Phase::WRITE_MODE; break;
    case Phase::FINAL_CONFIG: return Status::Ok();
    default: return Status::Error(Err::INVALID_PARAM, "Unexpected CONFIG phase");
  }
  return pending;
}

Status ApplySteps::readLimit(std::uint8_t pointer) {
  std::uint16_t raw = 0;
  const auto result = readWord(RegisterTransport::tracked(device), pointer, raw, budget.remainingMs);
  const auto status = budget.finishTransfer(result);
  auto& live = device._live;
  const bool verifying = state.phase == Phase::VERIFY_FIRST_LIMIT || state.phase == Phase::VERIFY_SECOND_LIMIT;
  const SensorSettings* expected = verifying ? &candidate : nullptr;
  if (!verifying && live.initialized) expected = &device._config.settings;
  const auto match = DeviceEvidence{device}.observeRegister(pointer, raw, result, expected, ConfigReadSource::APPLY);
  if (!status.ok()) return status;
  if (!match.ok() && (verifying || !state.replayingTarget)) return match;
  switch (state.phase) {
    case Phase::CURRENT_LOW: state.phase = Phase::CURRENT_HIGH; break;
    case Phase::CURRENT_HIGH: {
      const auto oldHigh = temperature::decodeCounts(raw);
      const auto oldLow = live.low->counts;
      if (candidate.limits.lowCounts > oldHigh) {
        state.firstLimit = command::highLimit;
        state.secondLimit = command::lowLimit;
      } else {
        state.firstLimit = command::lowLimit;
        state.secondLimit = command::highLimit;
      }
      // Never enter THERM with an inverted or unverified pair. An
      // existing THERM comparator can stay in THERM across ordered writes.
      if (oldLow > oldHigh || live.config->alertMode != AlertMode::THERM) {
        state.shutdown.alertMode = AlertMode::ALERT;
      }
      // A settings change checks the previously owned profile before replacing it.
      // Explicit replay may repair a drifted managed offset in shutdown.
      state.phase = !state.replayingTarget && device._config.settings.managedOffsetCounts
                   ? Phase::CURRENT_OFFSET : Phase::WRITE_SHUTDOWN;
      break;
    }
    // An ACK can leave the old limit in place. Confirm the first write
    // before the second can rely on its effect to keep the pair ordered.
    case Phase::VERIFY_FIRST_LIMIT: state.phase = Phase::WRITE_SECOND_LIMIT; break;
    case Phase::VERIFY_SECOND_LIMIT:
      if (candidate.managedOffsetCounts) {
        state.phase = Phase::WRITE_OFFSET;
      } else if (command::accessFor(device._config.model, command::offset) == command::Access::GUARDED_OFFSET) {
        state.phase = Phase::READ_OFFSET;
      } else {
        state.phase = beforeBaseline();
      }
      break;
    default: return Status::Error(Err::INVALID_PARAM, "Unexpected limit phase");
  }
  return pending;
}

ApplySteps::Phase ApplySteps::beforeBaseline() const noexcept {
  return state.shutdown.alertMode == candidate.alertMode ? Phase::BASELINE : Phase::ENABLE_THERM;
}

Status ApplySteps::readOffset() {
  std::uint16_t raw = 0;
  const auto result = readWord(RegisterTransport::tracked(device), command::offset, raw, budget.remainingMs);
  const auto status = budget.finishTransfer(result);
  const bool preflight = state.phase == Phase::CURRENT_OFFSET;
  const auto& expected = preflight ? device._config.settings : candidate;
  const auto match = DeviceEvidence{device}.observeRegister(command::offset, raw, result, &expected,
                                                            ConfigReadSource::APPLY);
  if (!status.ok()) return status;
  if (!match.ok()) return match;
  state.phase = preflight ? Phase::WRITE_SHUTDOWN : beforeBaseline();
  return pending;
}

Status ApplySteps::writeConfig(const SensorSettings& settings, Phase next) {
  const auto transport = RegisterTransport::tracked(device);
  std::uint16_t raw = 0;
  const auto encoding = encodeConfiguration(transport.binding.model, settings, raw);
  if (!encoding.ok()) return encoding;
  auto& live = device._live;
  const WriteAccess access{WritePurpose::STABLE_CONFIG, live.startupReady, state.lockedIdle};
  const auto result = writeWord(transport, command::config, raw, access, budget.remainingMs);
  // Only the adapter knows whether START was possible. Commit even a late
  // or ambiguous attempt before recording its effects or checking expiry.
  if (state.phase == Phase::WRITE_SHUTDOWN && result.attempted) commitTarget();
  DeviceEvidence{device}.observeWrite(command::config, raw, result);
  const auto status = budget.finishTransfer(result);
  if (!status.ok()) return status;
  if (state.phase == Phase::WRITE_MODE && settings.mode == Mode::CONTINUOUS) {
    live.continuousEntryMs = result.completedMs;
  }
  state.phase = next;
  return pending;
}

void ApplySteps::commitTarget() const {
  device._config.settings = candidate;
  auto& live = device._live;
  live.trust = ConfigTrust::DIRTY;
  live.baselineMs.reset();
  live.continuousEntryMs.reset();
  live.readyPending = false;
  live.verificationReads = 0;
}

Status ApplySteps::writeSettingWord(std::uint8_t pointer, Phase next) {
  auto purpose = WritePurpose::LIMIT;
  auto counts = candidate.limits.highCounts;
  if (pointer == command::offset) {
    purpose = WritePurpose::MANAGED_OFFSET;
    counts = *candidate.managedOffsetCounts;
  } else if (pointer == command::lowLimit) {
    counts = candidate.limits.lowCounts;
  }
  const auto raw = static_cast<std::uint16_t>(counts);
  auto& live = device._live;
  const auto result = writeWord(RegisterTransport::tracked(device), pointer, raw,
                                {purpose, live.startupReady, state.lockedIdle}, budget.remainingMs);
  DeviceEvidence{device}.observeWrite(pointer, raw, result);
  const auto status = budget.finishTransfer(result);
  if (!status.ok()) return status;
  state.phase = next;
  return pending;
}

Status ApplySteps::dispatch() {
  switch (state.phase) {
    case Phase::RESET_WAIT: {
      state.phase = Phase::IDENTITY;
      const auto elapsed = budget.previousMs - *device._pendingReset->originMs;
      const auto wait = budget.waitForUs(addressedResetUs, elapsed);
      if (!wait.inProgress() || budget.waiting()) return wait;
      return readIdentityStep();
    }
    case Phase::IDENTITY: return readIdentityStep();
    case Phase::GUARD: return readGuard();
    case Phase::ADOPT_CONFIG: return readAdoptionWord(command::config);
    case Phase::ADOPT_HIGH: return readAdoptionWord(command::highLimit);
    case Phase::ADOPT_LOW: return readAdoptionWord(command::lowLimit);
    case Phase::ADOPT_OFFSET: return readAdoptionWord(command::offset);
    case Phase::CURRENT_CONFIG:
    case Phase::VERIFY_SHUTDOWN:
    case Phase::BASELINE:
    case Phase::FINAL_CONFIG: return readConfig();
    case Phase::CURRENT_LOW: return readLimit(command::lowLimit);
    case Phase::CURRENT_HIGH: return readLimit(command::highLimit);
    case Phase::WRITE_SHUTDOWN: return writeConfig(state.shutdown, Phase::VERIFY_SHUTDOWN);
    case Phase::WRITE_FIRST_LIMIT: return writeSettingWord(state.firstLimit, Phase::VERIFY_FIRST_LIMIT);
    case Phase::VERIFY_FIRST_LIMIT: return readLimit(state.firstLimit);
    case Phase::WRITE_SECOND_LIMIT: return writeSettingWord(state.secondLimit, Phase::VERIFY_SECOND_LIMIT);
    case Phase::VERIFY_SECOND_LIMIT: return readLimit(state.secondLimit);
    case Phase::WRITE_OFFSET: return writeSettingWord(command::offset, Phase::READ_OFFSET);
    case Phase::CURRENT_OFFSET:
    case Phase::READ_OFFSET: return readOffset();
    case Phase::ENABLE_THERM:
      state.shutdown.alertMode = AlertMode::THERM;
      return writeConfig(state.shutdown, Phase::BASELINE);
    case Phase::WRITE_MODE: return writeConfig(candidate, Phase::FINAL_CONFIG);
  }
  return Status::Error(Err::INVALID_PARAM, "Unknown apply phase");
}

}  // namespace TMP11x::detail
