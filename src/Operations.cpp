#include "Operations.h"

#include "Acquisition.h"
#include "Apply.h"
#include "Programming.h"
#include "TMP11x/CommandTable.h"

namespace TMP11x {
namespace {

constexpr auto unavailable = Status::Error(Err::RESULT_NOT_AVAILABLE, "No operation result available");
using detail::OperationBudget;

}  // namespace

Status detail::Operations::admit(OperationKind kind, ReadKind readKind, const Config& candidate,
                                 std::uint32_t timeoutMs, TMP11x::OperationStep step, OperationToken& token) {
  if (device.jobOccupied()) return TMP11x::jobBusy;
  if (!device.isBound()) return Status::Error(Err::NOT_BOUND, "No sensor binding");
  const bool reading = kind == OperationKind::READ;
  if (reading && readKind > ReadKind::ONE_SHOT) return Status::Error(Err::INVALID_PARAM, "Unknown read kind");
  if (!step || kind > OperationKind::PROGRAM) return Status::Error(Err::UNSUPPORTED, "Operation engine unavailable");
  const auto& binding = device._config;
  if (!isValidInterval(timeoutMs) || timeoutMs < binding.clockResolutionMs) {
    return Status::Error(Err::INVALID_PARAM, "Timeout must cover at least one clock tick");
  }
  if (!binding.nowMs) return Status::Error(Err::CLOCK_REQUIRED, "Timed operation requires a clock");
  const auto sameBinding = device.validateSameBinding(candidate);
  if (!sameBinding.ok()) return sameBinding;

  const bool configure = kind == OperationKind::CONFIGURE;
  if (reading) {
    const auto admission = AcquisitionSteps::validateProfile(device, readKind);
    if (!admission.ok()) return admission;
  }
  if (configure && !device.isInitialized()) {
    return Status::Error(Err::NOT_INITIALIZED, "Managed initialization required");
  }
  if (configure && device.configTrust() != ConfigTrust::VERIFIED) {
    return Status::Error(Err::CONFIG_DIRTY, "Verified profile required");
  }
  const auto& settings = (configure || kind == OperationKind::ADOPT) ? candidate.settings : binding.settings;
  const auto profile = validateSettings(binding.model, settings);
  if (!profile.ok()) return profile;
  if (!reading && device._eepromUnsafe) return Status::Error(Err::EEPROM_UNSAFE, "Observed unlocked EEPROM");
  if (device._lastSerial == UINT32_MAX) return OperationBudget::workLimit;

  auto& job = device._job;
  if (reading) {
    const auto prepared = AcquisitionSteps{device, job.acquisition, job.budget, readKind, true}.prepare();
    if (!prepared.ok()) return prepared;
  }
  job.budget.start(binding, timeoutMs);
  job.staged = settings;
  job.step = step;
  job.result.kind = kind;
  if (reading) {
    job.result.readKind = readKind;
    job.result.readyAtAdmission = readKind == ReadKind::CONTINUOUS_FRESH && device._live.readyPending;
  }
  job.result.token = {&device, ++device._lastSerial};
  job.state = OperationState::ACTIVE;
  token = job.result.token;
  return OperationBudget::pending;
}

void detail::Operations::recordCallback(const TransferResult& transfer) noexcept {
  auto& job = device._job;
  ++job.result.callbackCount;
  if (transfer.attempted) job.result.lastPhysicalStatus = transfer.status;
  job.result.lastRead.reset();
  job.budget.finishTransfer(transfer);
}

void detail::Operations::recordRead(std::uint8_t pointer, std::uint16_t raw, const TransferResult& transfer) noexcept {
  recordCallback(transfer);
  auto& result = device._job.result;
  std::uint16_t mask = 0;
  if (pointer == command::temperature) mask = command::dataReady;
  if (pointer == command::config) {
    if (transfer.status.ok()) {
      mask = decodeConfiguration(raw).readClearMask;
      result.observedFlags |= raw & (command::dataReady | command::highFlag | command::lowFlag);
    } else {
      mask = command::dataReady | command::highFlag | command::lowFlag;
    }
  }
  if (transfer.status.ok()) {
    result.readClearMask |= mask;
    auto& word = result.lastRead.emplace();
    word.pointer = pointer;
    word.raw = raw;
    word.observedAtMs = transfer.completedMs;
    word.readClearMask = mask;
  } else {
    result.possibleReadClearMask |= mask;
  }
}

void detail::Operations::recordWrite(const TransferResult& transfer) noexcept {
  recordCallback(transfer);
  if (transfer.attempted) device._job.result.writePossible = true;
  else device._job.result.writeRefusal = transfer.status;
}

Status TMP11x::startInitialize(std::uint32_t, std::uint32_t timeoutMs, OperationToken& token) {
  return detail::ApplySteps::admitJob(*this, OperationKind::INITIALIZE, _config, timeoutMs, token);
}

Status TMP11x::startRecover(std::uint32_t, std::uint32_t timeoutMs, OperationToken& token) {
  return detail::ApplySteps::admitJob(*this, OperationKind::RECOVER, _config, timeoutMs, token);
}

Status TMP11x::startConfigure(const Config& candidate, std::uint32_t, std::uint32_t timeoutMs, OperationToken& token) {
  return detail::ApplySteps::admitJob(*this, OperationKind::CONFIGURE, candidate, timeoutMs, token);
}

Status TMP11x::startAdopt(const SensorSettings& candidate, std::uint32_t nowMs, std::uint32_t timeoutMs,
                          OperationToken& token) {
  return startAdopt(candidate, ReloadEvidence::UNKNOWN, nowMs, timeoutMs, token);
}

Status TMP11x::startAdopt(const SensorSettings& candidate, ReloadEvidence reload, std::uint32_t,
                          std::uint32_t timeoutMs, OperationToken& token) {
  const auto admission = validateAdoption(reload);
  if (!admission.ok()) return admission;
  auto config = _config;
  config.settings = candidate;
  return detail::ApplySteps::admitJob(*this, OperationKind::ADOPT, config, timeoutMs, token, reload);
}

Status TMP11x::startProgram(const ProgramRequest& request, std::uint32_t, std::uint32_t timeoutMs,
                            OperationToken& token) {
  return detail::ProgramSteps::admit(*this, request, timeoutMs, token);
}

Status TMP11x::startRead(ReadKind kind, std::uint32_t, std::uint32_t timeoutMs, OperationToken& token) {
  return detail::Operations{*this}.admit(OperationKind::READ, kind, _config, timeoutMs,
                                        detail::AcquisitionSteps::dispatchJob, token);
}

Status TMP11x::finishJob(Status status) noexcept {
  auto& result = _job.result;
  if (!status.ok() && _job.step == detail::AcquisitionSteps::dispatchJob) {
    detail::AcquisitionSteps::discardClaimedReady(*this, _job.acquisition, *result.readKind);
  }
  if (status.ok() && result.kind == OperationKind::READ && result.sample) publishSample(*result.sample);
  else result.sample.reset();
  if (_job.step == detail::ApplySteps::dispatchJob) {
    detail::ApplySteps::forJob(*this).finish(status);
    if (status.ok()) {
      result.lastRead->trust = _live.trust;
      result.lastRead->profileGeneration = _live.profileGeneration;
    }
  }
  if (result.kind == OperationKind::PROGRAM) detail::ProgramSteps::finish(*this, status);
  result.status = status;
  _job.state = OperationState::RESULT_PENDING;
  return status;
}

Status TMP11x::poll(std::uint32_t, std::uint8_t maxTransfers) {
  if (_job.state == OperationState::FREE) return unavailable;
  auto& result = _job.result;
  if (_job.state == OperationState::RESULT_PENDING) return result.status;
  auto& budget = _job.budget;
  if (!maxTransfers) {
    budget.advance(_config.nowMs(_config.timeUser));
    return budget.remainingMs ? OperationBudget::pending : finishJob(OperationBudget::timeout);
  }

  for (unsigned dispatch = 0; dispatch < 32 && maxTransfers; ++dispatch) {
    const auto due = budget.beforeDispatch(_config.nowMs(_config.timeUser));
    if (!due.ok()) return due.inProgress() ? due : finishJob(due);
    const auto count = result.callbackCount;
    _job.transferAvailable = true;
    auto status = _job.step(*this, budget.remainingMs);
    _job.transferAvailable = false;
    const bool called = count != result.callbackCount;
    if (called) {
      --maxTransfers;
      // The phase has now applied the read's effects, including any identity or trust change.
      if (result.lastRead) {
        result.lastRead->identity = _identity;
        result.lastRead->trust = _live.trust;
        result.lastRead->startupReady = _live.startupReady;
        result.lastRead->profileGeneration = _live.profileGeneration;
      }
      if (result.writeRefusal) status = *result.writeRefusal;
      else if (!result.lastPhysicalStatus->ok()) status = *result.lastPhysicalStatus;
    }
    // Local work can reach expiry after a timely callback. Check before
    // publishing success or deciding whether another dispatch is allowed.
    if (!called || status.ok() || status.inProgress()) budget.advance(_config.nowMs(_config.timeUser));
    if (!budget.remainingMs) return finishJob(OperationBudget::timeout);
    status = budget.afterDispatch(status);
    if (!status.inProgress()) return finishJob(status);
    if (budget.waiting()) break;
  }
  return OperationBudget::pending;
}

Status TMP11x::cancel() noexcept {
  if (_job.state == OperationState::FREE) return unavailable;
  if (_job.state == OperationState::RESULT_PENDING) return jobBusy;
  return finishJob(Status::Error(Err::CANCELLED, "Operation cancelled"));
}

Status TMP11x::takeResult(OperationToken token, OperationResult& out) noexcept {
  if (_job.state != OperationState::RESULT_PENDING) return unavailable;
  if (token != _job.result.token) return Status::Error(Err::TOKEN_MISMATCH, "Token does not match retained result");
  out = _job.result;
  _job = {};
  return Status::Ok();
}

OperationSnapshot TMP11x::getOperationSnapshot() const noexcept {
  if (!jobOccupied()) return {};
  OperationSnapshot snapshot{_job.state, _job.result.token, _job.result.kind, _job.result.readKind, std::nullopt,
                             _job.result.writePossible};
  if (resultPending()) snapshot.terminalStatus = _job.result.status;
  else snapshot.nextPollAtMs = _job.budget.nextPollAtMs();
  return snapshot;
}

}  // namespace TMP11x
