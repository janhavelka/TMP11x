#include "Programming.h"

#include "DeviceEvidence.h"
#include "Identity.h"
#include "ModelDescriptor.h"
#include "Operations.h"
#include "TMP11x/Temperature.h"

namespace TMP11x::detail {
namespace {

constexpr auto pending = OperationBudget::pending;

constexpr std::uint16_t bit(std::uint8_t pointer) noexcept {
  return static_cast<std::uint16_t>(1u << pointer);
}

constexpr auto limitProfile = bit(command::config) | bit(command::highLimit) | bit(command::lowLimit);

bool invertedTherm(std::uint16_t config, std::uint16_t high, std::uint16_t low) noexcept {
  return (config & command::therm) && temperature::decodeCounts(low) > temperature::decodeCounts(high);
}

constexpr struct {
  SettingsField field;
  std::uint8_t pointer;
} settingsMap[] = {
    {SettingsField::CONFIG, command::config},
    {SettingsField::HIGH_LIMIT, command::highLimit},
    {SettingsField::LOW_LIMIT, command::lowLimit},
    {SettingsField::OFFSET, command::offset},
};

Status makePlan(Model model, const ProgramRequest& request, ProgramPlan& plan) {
  if (request.fields) {
    const auto status = selectDefaults(model, request.settings, request.fields, plan);
    if (!status.ok()) return status;
    if ((plan.selected & bit(command::config)) && request.settings.mode != Mode::SHUTDOWN) {
      return Status::Error(Err::UNSUPPORTED, "Only shutdown-start CONFIG can be programmed");
    }
  }

  const auto& map = *findModelDescriptor(model);
  for (std::size_t i = 0; i < request.data.size(); ++i) {
    if (!request.data[i]) continue;
    if (i >= map.capabilities.eepromWordCount) {
      return Status::Error(Err::INVALID_PARAM, "Unmapped EEPROM data word");
    }
    if (request.consent != TraceabilityLoss::ACKNOWLEDGE) {
      return Status::Error(Err::INVALID_PARAM, "Acknowledge possible loss of traceability");
    }
    const auto pointer = map.eepromPointers[i];
    plan.selected |= bit(pointer);
    plan.words[pointer] = *request.data[i];
  }
  if (!plan.selected) return Status::Error(Err::INVALID_PARAM, "Select a stored word");
  return Status::Ok();
}

// Reject contradictions in an owner-reconstructed terminal record. Only the
// owner can attest that it covers the last possible dispatch on this unit.
bool validHistory(const Config& binding, const ProgramPlan& history) noexcept {
  const auto& original = history.original;
  const auto& id = original.identity;
  IdentityInfo decoded;
  if (id.model != binding.model || id.i2cAddress != binding.i2cAddress || !id.rawValid ||
      !id.compatible || !decodeIdentity(binding, id.raw, decoded).ok()) return false;
  if (id.group != decoded.group || id.revisionValid != decoded.revisionValid ||
      id.revision != decoded.revision) return false;
  if (!original.lock || original.lock->busy() || original.lock->unlocked() || original.failedPointer ||
      !history.unlockStatus || !isAttemptResult(history.unlockStatus->code)) return false;

  const auto& model = *findModelDescriptor(binding.model);
  const auto& caps = model.capabilities;
  if (history.selected & bit(command::config)) {
    const auto config = history.words[command::config];
    if ((config & ~caps.storedConfigMask) || decodeConfiguration(config).mode != ObservedMode::SHUTDOWN) {
      return false;
    }
  }
  if ((history.selected & limitProfile) == limitProfile &&
      invertedTherm(history.words[command::config], history.words[command::highLimit],
                    history.words[command::lowLimit])) return false;
  const auto count = (history.selected & caps.traceabilityMask) ? caps.eepromWordCount : 0;
  if (original.wordCount != count) return false;
  for (std::uint8_t i = 0; i < original.wordCount; ++i) {
    const auto pointer = model.eepromPointers[i];
    if (original.words[i].pointer != pointer) return false;
    // Any skip implies a qualified image. Every original shadow had to
    // agree with that image before the job compared all selected words.
    if (history.skipped && (history.selected & bit(pointer))) {
      const bool matched = original.words[i].raw == history.words[pointer];
      if (matched != bool(history.skipped & bit(pointer))) return false;
    }
  }
  const auto locations = caps.traceabilityMask | bit(command::config) | bit(command::highLimit) |
                         bit(command::lowLimit) | bit(command::offset);
  if ((history.selected & ~locations) || (history.skipped & ~history.selected)) return false;
  const auto pendingWords = history.selected & ~history.skipped;
  if (!pendingWords || ((history.issued | history.failed) & ~pendingWords)) return false;
  if (!history.unlockStatus->ok() && (history.issued || history.failed)) return false;
  if ((history.ambiguous & ~history.issued) || (history.ambiguous & ~history.failed) ||
      (history.ambiguous && !history.powerCycleRequired)) return false;
  if (history.completed != (history.issued & ~history.failed)) return false;

  // The job visits a prefix in pointer order. At most the next location
  // can be interrupted or refused. Unvisited words carry no cycle charge.
  bool stopped = false;
  for (std::uint8_t p = 1; p < history.words.size(); ++p) {
    if (!(pendingWords & bit(p))) continue;
    if (stopped && ((history.issued | history.failed) & bit(p))) return false;
    if (!(history.completed & bit(p))) stopped = true;
  }
  return true;
}

}  // namespace

Status selectDefaults(Model model, const SensorSettings& settings, std::uint8_t fields, ProgramPlan& plan) noexcept {
  std::uint8_t remaining = fields;
  for (const auto& entry : settingsMap) {
    const auto field = static_cast<std::uint8_t>(entry.field);
    if (fields & field) plan.selected |= bit(entry.pointer);
    remaining &= ~field;
  }
  if (!fields || remaining) return Status::Error(Err::INVALID_PARAM, "Select stored settings fields");
  const auto offset = bit(command::offset);
  if ((plan.selected & offset) && !findModelDescriptor(model)->capabilities.hasOffset) {
    return Status::Error(Err::UNSUPPORTED, "Selected model has no temperature offset");
  }
  std::uint16_t config = 0;
  const auto encoded = encodeConfiguration(model, settings, config);
  if (!encoded.ok()) return encoded;
  if (plan.selected & offset) {
    if (!settings.managedOffsetCounts) return Status::Error(Err::INVALID_PARAM, "No managed offset target");
    plan.words[command::offset] = static_cast<std::uint16_t>(*settings.managedOffsetCounts);
  }
  if (plan.selected & bit(command::config)) plan.words[command::config] = config;
  if (plan.selected & bit(command::highLimit)) {
    plan.words[command::highLimit] = static_cast<std::uint16_t>(settings.limits.highCounts);
  }
  if (plan.selected & bit(command::lowLimit)) {
    plan.words[command::lowLimit] = static_cast<std::uint16_t>(settings.limits.lowCounts);
  }
  return Status::Ok();
}

std::uint16_t matchingWords(Model model, const ProgramPlan& plan,
                            const std::array<std::uint16_t, 16>& image) noexcept {
  const auto configMask = findModelDescriptor(model)->capabilities.storedConfigMask;
  std::uint16_t matches = 0;
  for (std::uint8_t pointer = 1; pointer < plan.words.size(); ++pointer) {
    if (!(plan.selected & bit(pointer))) continue;
    const auto mask = pointer == command::config ? configMask : command::wholeWord;
    if ((image[pointer] & mask) == plan.words[pointer]) matches |= bit(pointer);
  }
  return matches;
}

std::uint8_t matchingSettings(std::uint16_t pointers) noexcept {
  std::uint8_t fields = 0;
  for (const auto& entry : settingsMap) {
    if (pointers & bit(entry.pointer)) fields |= static_cast<std::uint8_t>(entry.field);
  }
  return fields;
}

Status ProgramSteps::admit(TMP11x& device, const ProgramRequest& request,
                           std::uint32_t timeoutMs, OperationToken& token) {
  if (device.jobOccupied()) return TMP11x::jobBusy;
  if (!device.isBound()) return Status::Error(Err::NOT_BOUND, "No sensor binding");
  if (device._session) {
    return Status::Error(Err::EEPROM_UNSAFE, "Unresolved programming session");
  }
  const auto& binding = device._config;
  if (!binding.i2cSessionWrite) return Status::Error(Err::UNSUPPORTED, "No session write callback");
  ProgramPlan plan;
  const auto selected = makePlan(binding.model, request, plan);
  if (!selected.ok()) return selected;
  // Unselected words retain their stored values, even if the request supplies others.
  const auto& image = device._live.powerOnImage;
  if (image && (plan.selected & limitProfile)) {
    const auto stored = [&](std::uint8_t p) {
      return (plan.selected & bit(p)) ? plan.words[p] : (*image)[p];
    };
    if (invertedTherm(stored(command::config), stored(command::highLimit), stored(command::lowLimit))) {
      return Status::Error(Err::INVALID_CONFIG, "Stored THERM low limit exceeds high limit");
    }
  }
  const auto status = Operations{device}.admit(OperationKind::PROGRAM, ReadKind::LATEST, binding,
                                              timeoutMs, dispatch, token);
  if (!status.inProgress()) return status;

  auto& job = device._job;
  plan.original.identity.model = binding.model;
  plan.original.identity.i2cAddress = binding.i2cAddress;
  job.result.program = plan;
  // Keep the bound replay target intact. Use ALERT during shutdown because
  // the live limit pair may be unknown and unsuitable for THERM.
  job.staged.mode = Mode::SHUTDOWN;
  job.staged.alertMode = AlertMode::ALERT;
  auto& reset = device._pendingReset;
  if (reset && reset->address == binding.i2cAddress) {
    if (!reset->originMs) reset->originMs = job.budget.previousMs;
    job.program.phase = Phase::RESET_WAIT;
  }
  return status;
}

bool ProgramSteps::allows(const RegisterTransport& transport, WriteAccess access,
                          std::uint8_t pointer, std::uint16_t value) noexcept {
  const auto* device = transport.owner;
  if (!device || &transport.binding != &device->_config || !device->_session) return false;
  const auto& job = device->_job;
  if (!device->operationActive() || job.step != dispatch || !job.transferAvailable ||
      access.session != job.result.token || !device->_live.startupReady || !access.startupReady) return false;

  const auto& session = *device->_session;
  if (access.purpose == WritePurpose::SESSION_UNLOCK) {
    return job.program.phase == Phase::UNLOCK && access.lockedIdle && !session.unlockStatus &&
           pointer == command::eepromUnlock && value == command::unlock;
  }
  return access.purpose == WritePurpose::SESSION_PROGRAM && job.program.phase == Phase::PROGRAM &&
         pointer == job.program.pointer && pointer < session.words.size() &&
         (session.selected & bit(pointer)) && !((session.skipped | session.issued) & bit(pointer)) &&
         value == session.words[pointer];
}

void ProgramSteps::finish(TMP11x& device, Status status) noexcept {
  if (!device._session) return;
  auto& session = *device._session;
  // Includes expiry while parked or on a zero-transfer poll. Late publication
  // cannot undo a timely idle read, and unlocking alone does not program a word.
  if (device._job.program.awaitingIdle && status.is(Err::OPERATION_TIMEOUT)) {
    session.powerCycleRequired = true;
  }
  session.failed |= session.issued & ~session.completed;
  device._job.result.program = session;
}

Status ProgramSteps::restore(TMP11x& device, ProgramHistory evidence, const ProgramPlan& history) noexcept {
  if (device.jobOccupied()) return TMP11x::jobBusy;
  if (!device.isBound()) return Status::Error(Err::NOT_BOUND, "No sensor binding");
  auto& session = device._session;
  if (session) {
    if (session->selected || !DeviceEvidence{device}.sessionTargetBound()) {
      return Status::Error(Err::EEPROM_UNSAFE, "Cannot replace pending session");
    }
  } else {
    if (device._eepromUnsafe) return Status::Error(Err::EEPROM_UNSAFE, "Existing EEPROM hazard");
    // No real session has an empty selection. Reserve this target even if
    // the owner cannot yet recover its record, including across a rebind.
    auto& target = session.emplace().original.identity;
    target.model = device._config.model;
    target.i2cAddress = device._config.i2cAddress;
  }
  device.invalidateDeviceState();
  device._needsIdle |= device.targetBit();
  if (evidence != ProgramHistory::SAME_UNIT_COMPLETE || !validHistory(device._config, history)) {
    return Status::Error(Err::EEPROM_UNSAFE, "Complete same-unit programming history required");
  }
  session = history;
  session->awaitingReload = false;  // A new clock epoch requires new idle evidence.
  return Status::Ok();
}

Status ProgramSteps::verifyIdle(TMP11x& device, TMP11x* const* aliases, std::size_t count) {
  if (device.jobOccupied()) return TMP11x::jobBusy;
  if (!device._session || !device.isBound()) return Status::Error(Err::INVALID_CONFIG, "No bound session");
  if (!device._session->selected) return Status::Error(Err::EEPROM_UNSAFE, "Unknown programming history");
  bool listed = false;
  for (std::size_t i = 0; aliases && i < count; ++i) listed |= aliases[i] == &device;
  if (!listed) return Status::Error(Err::INVALID_PARAM, "Missing programming owner");
  // A rebind may have changed the clock epoch. Wait the full interval from entry.
  const auto status = verifyGeneralCallIdle(aliases, count);
  if (status.ok()) device._session->awaitingReload = true;
  return status;
}

Status ProgramSteps::verifyReload(TMP11x& device, ProgramReload reload, ProgramVerification& out) {
  out = {};
  if (device.jobOccupied()) return TMP11x::jobBusy;
  if (!device.isBound()) return Status::Error(Err::NOT_BOUND, "No sensor binding");
  if (!device._session) return Status::Error(Err::RESULT_NOT_AVAILABLE, "No pending session");
  const auto& session = *device._session;
  if (!session.selected) return Status::Error(Err::EEPROM_UNSAFE, "Unknown programming history");
  out.session = session;
  const auto& binding = device._config;
  const auto& target = session.original.identity;
  DeviceEvidence evidence{device};
  if (!evidence.sessionTargetBound()) {
    return Status::Error(Err::INVALID_CONFIG, "Restore the programming target");
  }
  if (reload == ProgramReload::SAME_UNIT_GENERAL_CALL) {
    if (!session.awaitingReload || session.powerCycleRequired) {
      return Status::Error(Err::EEPROM_UNSAFE, "Session requires a witnessed power cycle");
    }
  } else if (reload != ProgramReload::SAME_UNIT_POWER_CYCLE) {
    return Status::Error(Err::INVALID_PARAM, "Witnessed reload of the same unit required");
  }

  evidence.invalidateForReset();
  const auto timing = OperationBudget::validateTiming(binding);
  if (!timing.ok()) return timing;
  OperationBudget budget;
  budget.start(binding, binding.operationTimeoutMs);
  out.failedPointer = command::deviceId;
  const auto id = evidence.identifyAfterReset(budget);
  if (id.transfer.status.ok()) out.identity = device._identity;
  if (!id.status.ok()) return id.status;
  if (id.revisionChanged || out.identity.raw != target.raw) {
    return Status::Error(Err::IDENTITY_MISMATCH, "Programming target changed", out.identity.raw);
  }

  out.failedPointer = command::eepromUnlock;
  const auto transport = RegisterTransport::tracked(device);
  do {
    const auto grant = budget.awaitDispatch(binding, out.lock ? 1000 : startupWaitUs);
    if (!grant.ok()) return grant;
    device._live.startupReady = true;
    std::uint16_t raw = 0;
    const auto guard = readWord(transport, command::eepromUnlock, raw, budget.remainingMs);
    if (guard.status.ok()) {
      out.lock = EepromLockObservation{raw, guard.completedMs};
      // Keep the sticky session lockout until every issued location has been read.
      evidence.observeGuard(raw, guard.completedMs);
    }
    const auto status = budget.finishTransfer(guard);
    if (!status.ok()) return status;
    if (out.lock->unlocked()) return Status::Error(Err::EEPROM_UNSAFE, "Still unlocked after reload");
  } while (out.lock->busy());

  const auto configMask = findModelDescriptor(binding.model)->capabilities.storedConfigMask;
  for (std::uint8_t pointer = 1; pointer < session.words.size(); ++pointer) {
    if (!(session.issued & bit(pointer))) continue;
    out.failedPointer = pointer;
    const auto grant = budget.awaitDispatch(binding);
    if (!grant.ok()) return grant;
    auto& word = out.words[pointer];
    const auto read = readWord(transport, pointer, word, budget.remainingMs);
    const auto completed = budget.finishTransfer(read);
    if (command::accessFor(binding.model, pointer) != command::Access::PROTECTED_WORD) {
      const auto observed = evidence.observeRegister(pointer, word, read, nullptr,
                                                     ConfigReadSource::PROGRAM, completed.ok());
      if (completed.ok() && !observed.ok()) return observed;
    }
    if (!completed.ok()) return completed;
    if (pointer == command::config) {
      if (word & command::configBusy) {
        return Status::Error(Err::MEASUREMENT_NOT_READY, "CONFIG shows reload busy");
      }
      // A one-shot requires an intervening write even when the stored bits match.
      if (device._live.config->mode == ObservedMode::ONE_SHOT) {
        return Status::Error(Err::INVALID_CONFIG, "One-shot mode contradicts witnessed reload");
      }
    }
    const auto mask = pointer == command::config ? configMask : command::wholeWord;
    out.checked |= bit(pointer);
    if ((word ^ session.words[pointer]) & mask) out.mismatched |= bit(pointer);
  }

  out.failedPointer.reset();
  out.reloadedLocked = true;
  device._session.reset();
  device._eepromUnsafe = false;
  if (out.mismatched) return Status::Error(Err::CONFIG_MISMATCH, "Reloaded words differ", out.mismatched);
  return Status::Ok();
}

Status ProgramSteps::dispatch(TMP11x& device, std::uint32_t remainingMs) {
  auto& job = device._job;
  auto& phase = job.program.phase;
  auto& plan = device._session ? *device._session : *job.result.program;
  auto& original = plan.original;
  const auto model = device._config.model;
  const auto& caps = findModelDescriptor(model)->capabilities;
  auto& budget = job.budget;
  auto& live = device._live;
  DeviceEvidence evidence{device};
  const auto transport = RegisterTransport::tracked(device);
  switch (phase) {
    case Phase::RESET_WAIT: {
      phase = Phase::IDENTITY;
      const auto elapsed = budget.previousMs - *device._pendingReset->originMs;
      return budget.waitForUs(addressedResetUs, elapsed);
    }
    case Phase::IDENTITY: {
      original.failedPointer = command::deviceId;
      const auto id = evidence.identify(budget);
      if (id.transfer.status.ok()) {
        original.identity = device._identity;
        original.identityAtMs = id.transfer.completedMs;
      }
      const auto status = id.sameTargetStatus();
      if (!status.ok()) return status;
      original.failedPointer.reset();
      phase = (plan.selected & caps.traceabilityMask) ? Phase::ORIGINALS : Phase::GUARD;
      return live.startupReady ? pending : budget.waitForUs(startupWaitUs);
    }
    case Phase::ORIGINALS: {
      live.startupReady = true;
      const auto status = evidence.readOriginal(original, budget);
      if (!status.ok()) return status;
      if (original.wordCount == caps.eepromWordCount) phase = Phase::GUARD;
      return pending;
    }
    case Phase::GUARD: {
      live.startupReady = true;
      original.failedPointer = command::eepromUnlock;
      const auto status = evidence.readGuard(budget, &original.lock);
      if (!status.ok()) return status;
      original.failedPointer.reset();
      // Decide only after every observation that can revoke the image.
      if (live.powerOnImage) plan.skipped = matchingWords(model, plan, *live.powerOnImage);
      if (plan.skipped == plan.selected) return Status::Ok();
      phase = Phase::SHUTDOWN;
      return pending;
    }
    case Phase::SHUTDOWN: {
      std::uint16_t raw = 0;
      const auto encoded = encodeConfiguration(model, job.staged, raw);
      if (!encoded.ok()) return encoded;
      const auto write = writeWord(transport, command::config, raw,
                                   {WritePurpose::STABLE_CONFIG, live.startupReady, true}, remainingMs);
      evidence.observeProgramShutdown(raw, write);
      const auto status = budget.finishTransfer(write);
      if (!status.ok()) return status;
      phase = Phase::VERIFY;
      return pending;
    }
    case Phase::VERIFY: {
      std::uint16_t raw = 0;
      const auto read = readWord(transport, command::config, raw, remainingMs);
      const auto status = budget.finishTransfer(read);
      const auto observed = evidence.observeRegister(command::config, raw, read, nullptr,
                                                      ConfigReadSource::PROGRAM, status.ok());
      if (!status.ok()) return status;
      if (!observed.ok()) return observed;
      if (raw & command::configBusy) {
        phase = Phase::RENEW_GUARD;
        return budget.waitForUs(1000);
      }
      const auto match = compareExpectedRegister(model, job.staged, command::config, raw);
      if (!match.ok()) return match;
      phase = Phase::FINAL_GUARD;
      return pending;
    }
    case Phase::RENEW_GUARD:
    case Phase::FINAL_GUARD: {
      const auto guard = evidence.readTimedGuard(budget);
      // BUSY after verification invalidates the earlier shutdown observation.
      if (guard.inProgress()) phase = Phase::RENEW_GUARD;
      if (!guard.ok()) return guard;
      phase = phase == Phase::FINAL_GUARD ? Phase::UNLOCK : Phase::VERIFY;
      return pending;
    }
    case Phase::UNLOCK: {
      // Reserve the physical lockout before dispatch. Only a proven refusal can undo it.
      auto& session = device._session.emplace(plan);
      const auto write = writeWord(transport, command::eepromUnlock, command::unlock,
                                   {WritePurpose::SESSION_UNLOCK, live.startupReady, true, job.result.token},
                                   remainingMs);
      if (!write.attempted) {
        if (write.completedMs) plan.unlockStatus = write.status;
        device._session.reset();
        return budget.finishTransfer(write);
      }
      session.unlockStatus = write.status;
      session.lastPossibleWriteMs = write.completedMs;
      device._eepromUnsafe = true;
      live.initialized = false;
      device._needsIdle |= device.targetBit();
      device._confirmedIdle &= ~device.targetBit();
      phase = Phase::CHECK_UNLOCK;
      const auto status = budget.finishTransfer(write);
      return status.ok() ? pending : status;
    }
    case Phase::CHECK_UNLOCK:
    case Phase::CHECK_PROGRAM: {
      std::uint16_t raw = 0;
      const auto read = readWord(transport, command::eepromUnlock, raw, remainingMs);
      if (read.status.ok() && (raw & command::unlockBusy)) job.program.awaitingIdle = true;
      const auto status = budget.finishTransfer(read);
      if (!status.ok()) return status;
      if (!(raw & command::unlock)) return Status::Error(Err::EEPROM_UNSAFE, "Lost session unlock");
      if (raw & command::unlockBusy) return budget.waitForUs(1000);

      job.program.awaitingIdle = false;
      auto& pointer = job.program.pointer;
      if (phase == Phase::CHECK_PROGRAM) plan.completed |= bit(pointer);
      while (++pointer < plan.words.size()) {
        if ((plan.selected & bit(pointer)) && !(plan.skipped & bit(pointer))) {
          phase = Phase::PROGRAM;
          return pending;
        }
      }
      plan.awaitingReload = true;
      device._confirmedIdle |= device.targetBit();
      return Status::Ok();
    }
    case Phase::PROGRAM: {
      const auto pointer = job.program.pointer;
      const auto value = plan.words[pointer];
      const auto write = writeWord(transport, pointer, value,
                                   {WritePurpose::SESSION_PROGRAM, live.startupReady, false, job.result.token},
                                   remainingMs);
      if (!write.attempted) {
        if (write.completedMs) plan.failed |= bit(pointer);
        return budget.finishTransfer(write);
      }
      plan.issued |= bit(pointer);
      plan.lastPossibleWriteMs = write.completedMs;
      if (!write.status.ok()) {
        plan.ambiguous |= bit(pointer);
        plan.powerCycleRequired = true;
      }
      evidence.observeWrite(pointer, value, write);
      job.program.awaitingIdle = true;
      phase = Phase::CHECK_PROGRAM;
      const auto status = budget.finishTransfer(write);
      return status.ok() ? budget.waitForUs(programWaitUs) : status;
    }
  }
  return Status::Error(Err::INVALID_CONFIG, "Unexpected commissioning phase");
}

}  // namespace TMP11x::detail

namespace TMP11x {

Status TMP11x::programPowerOnDefaults(const SensorSettings& settings, std::uint8_t fields, OperationResult& out) {
  return programPowerOnDefaults(ProgramRequest{settings, fields}, out);
}

Status TMP11x::programPowerOnDefaults(const ProgramRequest& request, OperationResult& out) {
  OperationToken token;
  const auto admission = startProgram(request, 0, _config.operationTimeoutMs, token);
  if (!admission.inProgress()) {
    out = {};
    out.kind = OperationKind::PROGRAM;
    out.status = admission;
    return admission;
  }
  // Use the slot's single deadline and work limits, including during BUSY waits.
  while (operationActive()) poll(0, 32);
  const auto taken = takeResult(token, out);
  return taken.ok() ? out.status : taken;
}

Status TMP11x::restoreProgrammingSession(ProgramHistory evidence, const ProgramPlan& history) noexcept {
  return detail::ProgramSteps::restore(*this, evidence, history);
}

Status TMP11x::verifyProgrammingIdle(TMP11x* const* aliases, std::size_t count) {
  return detail::ProgramSteps::verifyIdle(*this, aliases, count);
}

Status TMP11x::verifyProgrammingReload(ProgramReload reload, ProgramVerification& out) {
  return detail::ProgramSteps::verifyReload(*this, reload, out);
}

}  // namespace TMP11x
