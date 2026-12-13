#include "Acquisition.h"

#include "DeviceEvidence.h"
#include "LatestRead.h"
#include "Operations.h"
#include "TMP11x/Timing.h"
#include "TMP11x/CommandTable.h"

namespace TMP11x::detail {
namespace {

constexpr auto pending = OperationBudget::pending;
constexpr auto notReady = Status::Error(Err::MEASUREMENT_NOT_READY, "No eligible conversion result");

}  // namespace

Status Acquisition::start(std::optional<std::uint32_t> timeoutMs) {
  if (!_started) {
    _started = true;
    _status = admit(timeoutMs);
  }
  return _status;
}

Status Acquisition::admit(std::optional<std::uint32_t> timeoutMs) {
  if (!_device.isBound()) return Status::Error(Err::NOT_BOUND, "No sensor binding");
  const auto& binding = _device._config;
  if (_kind != ReadKind::LATEST && _kind != ReadKind::CONTINUOUS_FRESH && _kind != ReadKind::ONE_SHOT) {
    return Status::Error(Err::INVALID_PARAM, "Invalid acquisition kind");
  }
  if (_kind == ReadKind::ONE_SHOT && !timeoutMs) {
    return Status::Error(Err::INVALID_PARAM, "One-shot requires a time budget");
  }
  _timed = timeoutMs.has_value();
  if (timeoutMs) {
    if (!isValidInterval(*timeoutMs) || *timeoutMs < binding.clockResolutionMs) {
      return Status::Error(Err::INVALID_PARAM, "Acquisition budget must cover at least one tick");
    }
    if (!binding.nowMs) return Status::Error(Err::CLOCK_REQUIRED, "Timed acquisition requires a clock");
  }
  const auto profile = AcquisitionSteps::validateProfile(_device, _kind);
  if (!profile.ok()) return profile;
  const auto prepared = AcquisitionSteps{_device, _state, _budget, _kind, _timed}.prepare();
  if (!prepared.ok()) return prepared;
  if (timeoutMs) _budget.start(binding, *timeoutMs);
  else _budget.remainingMs = binding.i2cTimeoutMs;
  return pending;
}

Status AcquisitionSteps::validateProfile(const TMP11x& device, ReadKind kind) {
  const auto initialized = device.requireInitialized();
  if (!initialized.ok() || kind == ReadKind::LATEST) return initialized;
  const auto& live = device._live;
  if (!live.startupReady) return Status::Error(Err::NOT_INITIALIZED, "Missing startup proof");
  if (live.trust != ConfigTrust::VERIFIED) return Status::Error(Err::CONFIG_DIRTY, "Verified profile required");
  const auto requiredMode = kind == ReadKind::ONE_SHOT ? Mode::SHUTDOWN : Mode::CONTINUOUS;
  if (device._config.settings.mode != requiredMode) {
    return Status::Error(Err::INVALID_CONFIG, "Desired mode does not support this acquisition");
  }
  if (device._eepromUnsafe) return Status::Error(Err::EEPROM_UNSAFE, "Observed unlocked EEPROM");
  return Status::Ok();
}

Status AcquisitionSteps::prepare() {
  // An admitted acquisition takes ownership even if cancelled before its first transfer.
  if (device._live.shot == TMP11x::ShotState::TRIGGER_ONLY) device._live.shot = TMP11x::ShotState::UNKNOWN;
  if (kind == ReadKind::LATEST) {
    state.phase = Phase::TEMP;
    return Status::Ok();
  }
  const auto& binding = device._config;
  const auto& settings = binding.settings;
  const bool shot = kind == ReadKind::ONE_SHOT;
  if (shot) {
    const auto status = encodeConfiguration(binding.model, settings, state.shutdownWord);
    if (!status.ok()) return status;
    state.afterGuard = Phase::PREFLIGHT;
  }
  if (timed) {
    ConversionTiming timing{};
    const auto status = getConversionTiming(binding.model, settings.cycle, settings.averaging, timing);
    if (!status.ok()) return status;
    // Continuous entry uses the same active upper estimate + 10 ms slack
    // as the one-shot window. A managed trigger keeps its existing timing.
    state.firstWaitUs = shot ? timing.activeEstimate.maxUs : timing.oneShotWindowUs;
    state.intervalUs = shot ? 5000u : timing.nominalPeriodUs;
  }
  state.generation = device._live.profileGeneration;
  // A fresh request establishes its own guard.
  device._live.guardInterruption = {};
  device._live.guardBusyMs.reset();
  return Status::Ok();
}

Status AcquisitionSteps::dispatchJob(TMP11x& device, std::uint32_t) {
  auto& job = device._job;
  Sample sample{};
  AcquisitionSteps steps{device, job.acquisition, job.budget, *job.result.readKind, true};
  const auto status = steps.dispatch(sample);
  if (status.ok()) Operations{device}.stageSample(sample);
  return status;
}

void AcquisitionSteps::discardClaimedReady(TMP11x& device, const TMP11x::AcquisitionState& state,
                                           ReadKind kind) noexcept {
  // A fresh request in TEMP already claimed READY. Preserve its CONFIG flags
  // and the baseline, so a later request can wait for the next block.
  if (kind != ReadKind::LATEST && state.phase == Phase::TEMP) device._live.readyPending = false;
}

Status Acquisition::step(Sample& out) {
  if (!_status.inProgress()) return _status;
  const auto& binding = _device._config;
  _status = _timed ? _budget.beforeDispatch(binding.nowMs(binding.timeUser)) : Status::Ok();
  if (_status.ok()) {
    _status = AcquisitionSteps{_device, _state, _budget, _kind, _timed}.dispatch(out);
    if (_timed) _status = _budget.afterDispatch(_status);
  }
  if (!_status.ok() && !_status.inProgress()) {
    AcquisitionSteps::discardClaimedReady(_device, _state, _kind);
  }
  return _status;
}

Status Acquisition::run(Sample& out, std::optional<std::uint32_t> timeoutMs) {
  auto status = start(timeoutMs);
  while (status.inProgress()) status = step(out);
  return status;
}

Status AcquisitionSteps::finish(const TransferResult& result) noexcept {
  return timed ? budget.finishTransfer(result) : result.status;
}

Status AcquisitionSteps::renewGuard() {
  state.lockedIdle = false;
  if (!timed) return notReady;
  auto& busyMs = device._live.guardBusyMs;
  const auto elapsed = busyMs ? budget.previousMs - *busyMs : 0;
  busyMs.reset();
  device._live.guardInterruption = {};
  state.phase = Phase::GUARD;
  return budget.waitForUs(1000, elapsed);
}

Status AcquisitionSteps::preparePoll() {
  state.phase = Phase::POLL;
  if (device._live.readyPending) {
    state.phase = Phase::TEMP;
    return pending;
  }
  if (!timed) return pending;
  if (const auto entry = device._live.continuousEntryMs) {
    return budget.waitForUs(state.firstWaitUs, budget.previousMs - *entry);
  }
  // Credit time spent renewing the guard after a BUSY poll. In continuous
  // mode the verified generation's baseline can predate the operation.
  const auto origin = state.lastPollMs ? state.lastPollMs : device._live.baselineMs;
  if (!origin) return pending;  // Establish a boundary before waiting for a new block.
  return budget.waitForUs(state.intervalUs, budget.previousMs - *origin);
}

Status AcquisitionSteps::readGuard() {
  std::uint16_t raw = 0;
  const auto result = readWord(RegisterTransport::tracked(device), command::eepromUnlock, raw, budget.remainingMs);
  const auto guard = result.status.ok() ? DeviceEvidence{device}.observeGuard(raw, result.completedMs) : result.status;
  const auto status = finish(result);
  if (!status.ok()) return status;
  if (guard.is(Err::MEASUREMENT_NOT_READY)) return renewGuard();
  if (!guard.ok()) return guard;
  state.lockedIdle = true;
  state.phase = state.afterGuard;
  return state.phase == Phase::POLL ? preparePoll() : pending;
}

Status AcquisitionSteps::readConfig() {
  std::uint16_t raw = 0;
  const auto result = readWord(RegisterTransport::tracked(device), command::config, raw, budget.remainingMs);
  const auto status = finish(result);
  const auto match = DeviceEvidence{device}.observeRegister(command::config, raw, result, &device._config.settings,
                                                           ConfigReadSource::ACQUISITION, status.ok());
  if (!status.ok()) return status;
  if (!match.ok()) return match;
  if (state.phase == Phase::POLL) state.lastPollMs = result.completedMs;
  if (raw & command::configBusy) return renewGuard();
  switch (state.phase) {
    case Phase::PREFLIGHT: state.phase = Phase::SHUTDOWN; return pending;
    case Phase::BASELINE: state.phase = Phase::TRIGGER; return pending;
    default:
      if (!timed && !device._live.readyPending) return notReady;
      return preparePoll();
  }
}

Status AcquisitionSteps::writeConfig() {
  const bool trigger = state.phase == Phase::TRIGGER;
  const auto word = static_cast<std::uint16_t>(trigger ? state.shutdownWord | command::modeMask : state.shutdownWord);
  const auto purpose = trigger ? WritePurpose::ONE_SHOT : WritePurpose::STABLE_CONFIG;
  const auto result = writeWord(RegisterTransport::tracked(device), command::config, word,
                                {purpose, device._live.startupReady, state.lockedIdle}, budget.remainingMs);
  DeviceEvidence{device}.observeWrite(command::config, word, result);
  if (trigger && result.status.ok()) device._live.shot = TMP11x::ShotState::MANAGED;
  const auto status = finish(result);
  if (!status.ok()) return status;
  state.phase = trigger ? Phase::POLL : Phase::BASELINE;
  state.afterGuard = state.phase;
  return trigger ? budget.waitForUs(state.firstWaitUs) : pending;
}

Status AcquisitionSteps::dispatch(Sample& out) {
  const auto& live = device._live;
  if (kind != ReadKind::LATEST) {
    if (live.trust != ConfigTrust::VERIFIED || live.profileGeneration != state.generation) {
      return Status::Error(Err::CONFIG_DIRTY, "Acquisition profile is no longer current");
    }
    if (device._eepromUnsafe) return Status::Error(Err::EEPROM_UNSAFE, "Observed unlocked EEPROM");
    if (live.guardInterruption.is(Err::MEASUREMENT_NOT_READY)) return renewGuard();
    if (!live.guardInterruption.ok()) return live.guardInterruption;
  }
  switch (state.phase) {
    case Phase::GUARD: return readGuard();
    case Phase::PREFLIGHT:
    case Phase::BASELINE:
    case Phase::POLL: return readConfig();
    case Phase::SHUTDOWN:
    case Phase::TRIGGER: return writeConfig();
    case Phase::TEMP: {
      if (kind != ReadKind::LATEST && !live.readyPending) return notReady;
      return LatestRead{device}.read(out, timed ? &budget : nullptr, kind).status;
    }
  }
  return Status::Error(Err::INVALID_PARAM, "Unknown acquisition phase");
}

}  // namespace TMP11x::detail

namespace TMP11x {

Status TMP11x::triggerOneShot(TriggerResult& out) {
  out = {};
  if (jobOccupied()) return jobBusy;
  const auto admission = detail::AcquisitionSteps::validateProfile(*this, ReadKind::ONE_SHOT);
  if (!admission.ok()) return admission;
  const auto timing = detail::OperationBudget::validateTiming(_config);
  if (!timing.ok()) return timing;
  std::uint16_t word = 0;
  const auto encoded = encodeConfiguration(_config.model, _config.settings, word);
  if (!encoded.ok()) return encoded;
  word |= command::modeMask;

  detail::OperationBudget budget;
  budget.start(_config, _config.operationTimeoutMs);
  detail::DeviceEvidence evidence{*this};
  const auto guard = evidence.readGuard(budget);
  if (!guard.ok()) return guard;
  const auto due = budget.beforeDispatch(_config.nowMs(_config.timeUser));
  if (!due.ok()) return due;
  const bool quiescent = _live.shot == ShotState::QUIESCENT;
  const auto transfer = detail::writeWord(detail::RegisterTransport::tracked(*this), command::config, word,
      {detail::WritePurpose::ONE_SHOT, _live.startupReady, guard.ok()}, budget.remainingMs);
  evidence.observeWrite(command::config, word, transfer);
  if (transfer.attempted) {
    out = {transfer.status.ok(), transfer.completedMs, _live.profileGeneration};
    if (quiescent && out.acknowledged) _live.shot = ShotState::TRIGGER_ONLY;
  }
  return budget.finishTransfer(transfer);
}

}  // namespace TMP11x
