#include "DeviceEvidence.h"

#include "Identity.h"
#include "ModelDescriptor.h"
#include "OperationBudget.h"
#include "TMP11x/CommandTable.h"
#include "TMP11x/Temperature.h"

namespace TMP11x::detail {
namespace {

constexpr auto eepromBusy = Status::Error(Err::MEASUREMENT_NOT_READY, "EEPROM busy");

std::optional<SettingsField> fieldFor(std::uint8_t pointer) noexcept {
  switch (pointer) {
    case command::config: return SettingsField::CONFIG;
    case command::lowLimit: return SettingsField::LOW_LIMIT;
    case command::highLimit: return SettingsField::HIGH_LIMIT;
    case command::offset: return SettingsField::OFFSET;
    default: return std::nullopt;
  }
}

}  // namespace

IdentityResult DeviceEvidence::identifyAfterReset(OperationBudget& budget) {
  auto& reset = device._pendingReset;
  const bool pending = reset && reset->address == device._config.i2cAddress;
  std::uint32_t elapsedMs = 0;
  if (pending) {
    // Rebinding may have replaced the clock since the previous command.
    if (!reset->originMs) reset->originMs = budget.previousMs;
    elapsedMs = budget.previousMs - *reset->originMs;
  }
  const auto admission = budget.awaitDispatch(device._config, pending ? addressedResetUs : 0, elapsedMs);
  if (!admission.ok()) return {admission, {admission, false}};
  return identify(budget);
}

IdentityResult DeviceEvidence::identify(OperationBudget& budget) {
  auto& reset = device._pendingReset;
  if (reset && reset->address == device._config.i2cAddress) reset.reset();
  const auto previous = device._identity;
  auto id = readIdentity(RegisterTransport::tracked(device), device._identity, budget.remainingMs);
  // Even a late read can reveal a different revision within the compatible family.
  if (id.transfer.status.ok()) id.revisionChanged = observeIdentity(previous);
  const auto status = budget.finishTransfer(id.transfer);
  if (!status.ok()) id.status = status;
  return id;
}

bool DeviceEvidence::observeIdentity(const IdentityInfo& previous) noexcept {
  const auto& current = device._identity;
  const bool changed = previous.compatible && current.compatible && previous.raw != current.raw;
  if (!current.compatible || changed) device.clearLiveState();
  else checkImageWord(command::deviceId, current.raw);
  return changed;
}

void DeviceEvidence::checkImageWord(std::uint8_t pointer, std::uint16_t raw) noexcept {
  auto& image = device._live.powerOnImage;
  if (!image || pointer >= image->size() || pointer == command::temperature || pointer == command::eepromUnlock) return;
  const auto mask = pointer == command::config ? command::stableConfigMask : command::wholeWord;
  const auto changed = (*image)[pointer] ^ raw;
  if (changed & mask) image.reset();
}

Status DeviceEvidence::readGuard(OperationBudget& budget, std::optional<EepromLockObservation>* observation) {
  std::uint16_t raw = 0;
  const auto result = readWord(RegisterTransport::tracked(device), command::eepromUnlock, raw, budget.remainingMs);
  if (observation && result.status.ok()) *observation = EepromLockObservation{raw, result.completedMs};
  const auto guard = result.status.ok() ? observeGuard(raw, result.completedMs) : result.status;
  const auto status = budget.finishTransfer(result);
  return status.ok() ? guard : status;
}

Status DeviceEvidence::readTimedGuard(OperationBudget& budget, std::optional<EepromLockObservation>* observation) {
  const auto guard = readGuard(budget, observation);
  return guard.is(Err::MEASUREMENT_NOT_READY) ? budget.waitForUs(1000) : guard;
}

Status DeviceEvidence::observeGuard(std::uint16_t raw, std::optional<std::uint32_t> tick) noexcept {
  if (raw & command::unlock) {
    device._eepromUnsafe = true;
    requireIdleCheck();
  }
  if (device._eepromUnsafe) device._live.shot = TMP11x::ShotState::UNKNOWN;
  const bool busy = (raw & command::unlockBusy) != 0;
  if (busy) observeBusy(tick);
  if (device._eepromUnsafe) return Status::Error(Err::EEPROM_UNSAFE, "Observed unlocked EEPROM");
  return busy ? eepromBusy : Status::Ok();
}

void DeviceEvidence::requireIdleCheck() noexcept {
  device._live.powerOnImage.reset();
  device._needsIdle |= device.targetBit();
  device._confirmedIdle &= ~device.targetBit();
}

void DeviceEvidence::observeBusy(std::optional<std::uint32_t> tick) noexcept {
  requireIdleCheck();
  auto& live = device._live;
  if (live.guardInterruption.ok()) {
    live.guardInterruption = eepromBusy;
  }
  live.guardBusyMs = tick;
  if (live.shot != TMP11x::ShotState::MANAGED) live.shot = TMP11x::ShotState::UNKNOWN;
  live.readyPending = false;
}

bool DeviceEvidence::sessionTargetBound() const noexcept {
  if (!device._session) return false;
  const auto& target = device._session->original.identity;
  return device._config.model == target.model && device._config.i2cAddress == target.i2cAddress;
}

// The owner supplies the physical route. Contradictory alias evidence still vetoes
// a timed check or a broadcast, even when both IDs belong to a compatible family.
Status DeviceEvidence::checkSessionTarget(TMP11x* const* list, std::size_t count) const noexcept {
  if (!device._session) return Status::Ok();
  const auto& target = device._session->original.identity;
  if (!sessionTargetBound()) {
    return Status::Error(Err::INVALID_CONFIG, "Restore the programming target");
  }
  for (std::size_t i = 0; i < count; ++i) {
    const auto& alias = list[i]->_identity;
    if (alias.i2cAddress != target.i2cAddress) continue;
    if (alias.model != target.model || (alias.rawValid && alias.raw != target.raw)) {
      return Status::Error(Err::IDENTITY_MISMATCH, "Conflicting programming target", alias.raw);
    }
  }
  return Status::Ok();
}

Status DeviceEvidence::admitGeneralCall() const noexcept {
  if (device._session && device._session->powerCycleRequired) {
    return Status::Error(Err::EEPROM_UNSAFE, "Session requires a power cycle");
  }
  if (possiblyProgramming() || (device._needsIdle & ~device._confirmedIdle)) {
    return Status::Error(Err::EEPROM_UNSAFE, "Segment participant may be programming");
  }
  return Status::Ok();
}

void DeviceEvidence::observeGeneralCallIdle(std::uint16_t raw, const TransferResult& transfer, bool timely) noexcept {
  device.invalidateRetainedPointer();
  if (transfer.status.ok()) observeGuard(raw, transfer.completedMs);
  else device._live.guardInterruption = transfer.status;
  if (!timely || !transfer.status.ok() || (raw & command::unlockBusy)) {
    requireIdleCheck();
  } else {
    // Even a locked word proves idle only under uninterrupted ownership.
    // Retain the address history so invalidation requires a new timed read.
    device._confirmedIdle |= device.targetBit();
  }
}

void DeviceEvidence::invalidateForReset() noexcept {
  device.clearLiveState();
  device._alerts.possibleLoss = true;
  if (device._alerts.firstEvent) device._alerts.mixedOrUnknown = true;
}

AlertPinEffect DeviceEvidence::alertPinEffect() const noexcept {
  const auto& settings = device._config.settings;
  if (device._live.trust != ConfigTrust::VERIFIED || settings.pinFunction == PinFunction::DATA_READY) {
    return AlertPinEffect::UNSPECIFIED;
  }
  return settings.alertMode == AlertMode::THERM ? AlertPinEffect::THERM_HELD : AlertPinEffect::MAY_DEASSERT;
}

void DeviceEvidence::observeAlertResponse(const AlertResponse* response, AlertPinEffect route) noexcept {
  // The arbitration prose and timing diagrams disagree about CONFIG flags.
  // An indeterminate receive may have acknowledged an unidentified participant.
  device._alerts.possibleLoss = true;
  if (response) device._alerts.lastResponse = *response;
  if (route == AlertPinEffect::UNSPECIFIED) loseReadiness();
}

void DeviceEvidence::loseReadiness() noexcept {
  auto& live = device._live;
  live.readyPending = false;
  live.baselineMs.reset();
  live.continuousEntryMs.reset();
  live.readyHistoryUncertain = true;
  live.shot = TMP11x::ShotState::UNKNOWN;
}

void DeviceEvidence::markDirty(DirtyReason reason, SettingsField field) noexcept {
  auto& live = device._live;
  live.trust = ConfigTrust::DIRTY;
  live.shot = TMP11x::ShotState::UNKNOWN;
  if (live.dirtyReason == DirtyReason::NONE) live.dirtyReason = reason;
  live.affectedFields |= static_cast<std::uint8_t>(field);
  live.readyPending = false;
  live.baselineMs.reset();
  live.continuousEntryMs.reset();
}

void DeviceEvidence::observeTemperature(const TransferResult& transfer) noexcept {
  if (!transfer.attempted) return;
  if (!transfer.status.ok()) {
    device._live.guardInterruption = transfer.status;
    loseReadiness();
    return;
  }
  auto& live = device._live;
  live.readyPending = false;
  // TEMP clears READY without revealing whether a shot had finished.
  if (live.shot == TMP11x::ShotState::TRIGGER_ONLY) live.shot = TMP11x::ShotState::UNKNOWN;
  // This TEMP read acknowledged DATA_READY. A later indication belongs after it.
  if (!live.baselineMs && live.trust == ConfigTrust::VERIFIED &&
      device._config.settings.mode == Mode::CONTINUOUS) {
    live.baselineMs = transfer.completedMs;
  }
}

void DeviceEvidence::captureConfig(std::uint16_t raw, std::optional<std::uint32_t> tick,
                                   ConfigReadSource source, bool timely) noexcept {
  auto& live = device._live;
  auto& alerts = device._alerts;
  auto config = decodeConfiguration(raw);
  config.timestampValid = tick.has_value();
  config.observedAtMs = tick.value_or(0);
  live.config = config;
  // MOD=11 requires a write even when the stored bits still match shutdown.
  if (config.mode == ObservedMode::ONE_SHOT) live.powerOnImage.reset();
  alerts.lastConfigSource = source;
  alerts.lastConfigAtMs = tick;
  alerts.readClearMask = config.readClearMask;
  // Verification or diagnostics can already have acknowledged the first block.
  if (source == ConfigReadSource::ACQUISITION || config.dataReady) live.continuousEntryMs.reset();
  // A matching preflight still observes the current generation until the first write.
  if (config.eepromBusy) {
    observeBusy(tick);
  } else if (!timely && config.dataReady && live.shot == TMP11x::ShotState::TRIGGER_ONLY) {
    live.shot = TMP11x::ShotState::UNKNOWN;
  } else if (timely && live.trust == ConfigTrust::VERIFIED) {
    if (config.mode == ObservedMode::CONTINUOUS) {
      if (live.baselineMs) live.readyPending |= config.dataReady;
      else live.baselineMs = tick;  // The first observation only establishes a boundary.
    } else if (live.trigger == OwnedTrigger::CONFIRMED && config.dataReady) {
      // Only a shot issued across a clear boundary can establish the next one.
      // Trigger-only READY belongs to this observation, never to a managed read.
      if (live.shot == TMP11x::ShotState::TRIGGER_ONLY) {
        live.config->triggerReady = true;
        live.shot = TMP11x::ShotState::QUIESCENT;
      } else if (live.shot == TMP11x::ShotState::MANAGED) {
        live.readyPending = true;
        live.shot = TMP11x::ShotState::QUIESCENT;
      }
    }
  }
  // Read-only checks that acknowledge READY also pace the next poll.
  // Apply keeps the previous baseline through preflight and installs its
  // own boundary only on successful final verification.
  if (live.baselineMs && config.mode == ObservedMode::CONTINUOUS &&
      (source == ConfigReadSource::ACQUISITION || (config.dataReady && source != ConfigReadSource::APPLY))) {
    live.baselineMs = tick;
  }

  if (config.alertMode == AlertMode::THERM) {
    alerts.thermHigh = config.high;
    return;
  }
  alerts.thermHigh.reset();
  if (!config.high && !config.low) return;

  // Keep the first retained event's attribution when merging later events.
  if (!alerts.firstEvent) {
    alerts.firstEvent = AlertEventOrigin{source, config.mode, live.profileGeneration, tick};
  } else if (alerts.firstEvent->profileGeneration != live.profileGeneration ||
             alerts.firstEvent->source != source || alerts.firstEvent->mode != config.mode) {
    alerts.mixedOrUnknown = true;
  }
  if (live.trust != ConfigTrust::VERIFIED) alerts.mixedOrUnknown = true;
  alerts.pendingHigh |= config.high;
  alerts.pendingLow |= config.low;
}

Status DeviceEvidence::observeRegister(std::uint8_t pointer, std::uint16_t raw,
                                       const TransferResult& transfer, const SensorSettings* expected,
                                       ConfigReadSource source, bool timely) noexcept {
  if (!transfer.status.ok()) {
    if (transfer.attempted) device._live.guardInterruption = transfer.status;
    if (transfer.attempted && pointer == command::config) {
      loseReadiness();
      device._alerts.possibleLoss = true;
      device._alerts.thermHigh.reset();
    }
    return transfer.status;
  }
  auto& live = device._live;
  checkImageWord(pointer, raw);
  const bool verification = source == ConfigReadSource::VERIFICATION || source == ConfigReadSource::RESET;
  if (pointer == command::offset) {
    if (command::accessFor(device._config.model, pointer) != command::Access::GUARDED_OFFSET) {
      return Status::Error(Err::UNSUPPORTED, "Selected model has no temperature offset");
    }
    const bool managed = expected && expected->managedOffsetCounts.has_value();
    // Adoption establishes calibration from the live word. An earlier diagnostic
    // or failed candidate scan supplied no owned calibration baseline.
    const bool drift = source != ConfigReadSource::ADOPTION && !managed && live.offset &&
                       !live.offsetContinuityLost && live.offset->raw != raw;
    // An unexplained calibration change also breaks continuity of the profile
    // and its ready evidence. Keep the word that exposed the change.
    if (drift) {
      const auto completedReads = live.verificationReads;
      device.clearLiveState();
      if (verification) live.verificationReads = completedReads;
    }
    live.offset = OffsetObservation{raw, temperature::decodeCounts(raw), transfer.completedMs};
    live.offsetContinuityLost = drift;
    if (verification) {
      live.verificationReads |= static_cast<std::uint8_t>(SettingsField::OFFSET);
    }
    if (drift) return Status::Error(Err::CONFIG_MISMATCH, "Unmanaged temperature offset changed", pointer);
    if (managed) {
      const auto match = compareExpectedRegister(device._config.model, *expected, pointer, raw);
      if (match.is(Err::CONFIG_MISMATCH)) markDirty(DirtyReason::READBACK_MISMATCH, SettingsField::OFFSET);
      return match;
    }
    return Status::Ok();
  }
  const auto field = fieldFor(pointer);
  if (!field) return Status::Error(Err::INVALID_PARAM, "Expected an owned settings register", pointer);
  const auto match = expected ? compareExpectedRegister(device._config.model, *expected, pointer, raw, live.trigger)
                              : Status::Ok();
  if (match.is(Err::CONFIG_MISMATCH)) markDirty(DirtyReason::READBACK_MISMATCH, *field);
  if (pointer == command::config) {
    captureConfig(raw, transfer.completedMs, source, timely);
  } else {
    auto& limit = pointer == command::lowLimit ? live.low : live.high;
    limit = LimitObservation{raw, temperature::decodeCounts(raw), transfer.completedMs};
  }
  if (verification) live.verificationReads |= static_cast<std::uint8_t>(*field);
  return match;
}

Status DeviceEvidence::readOriginal(EepromSnapshot& out, OperationBudget& budget) {
  const auto& map = *findModelDescriptor(device._config.model);
  if (!device._live.startupReady || out.wordCount >= map.capabilities.eepromWordCount) {
    return Status::Error(Err::INVALID_CONFIG, "Expected startup proof and a mapped shadow");
  }
  const auto pointer = map.eepromPointers[out.wordCount];
  out.failedPointer = pointer;
  std::uint16_t raw{};
  const auto read = readWord(RegisterTransport::tracked(device), pointer, raw, budget.remainingMs);
  const auto status = budget.finishTransfer(read);
  if (read.status.ok()) {
    out.words[out.wordCount++] = {pointer, raw, read.completedMs};
    // A compatible ID cannot establish continuity when an untouched shadow changed.
    const auto& image = device._live.powerOnImage;
    if (image && (*image)[pointer] != raw) {
      device.clearLiveState();
      return status.ok() ? Status::Error(Err::INVALID_CONFIG, "EEPROM shadow changed since reload", pointer) : status;
    }
  }
  if (status.ok()) out.failedPointer.reset();
  return status;
}

void DeviceEvidence::observeProgramShutdown(std::uint16_t raw, const TransferResult& transfer) noexcept {
  if (!transfer.attempted) return;
  observeWrite(command::config, raw, transfer);
  markDirty(DirtyReason::PROGRAM_SHUTDOWN, SettingsField::CONFIG);
  loseReadiness();
  device._live.trigger = OwnedTrigger::NONE;
  device._live.verificationReads = 0;
  // Shutdown can interrupt a conversion and change the pin. Keep historical events.
  device._alerts.possibleLoss = true;
  if (device._alerts.firstEvent) device._alerts.mixedOrUnknown = true;
}

void DeviceEvidence::observeWrite(std::uint8_t pointer, std::uint16_t raw,
                                  const TransferResult& transfer) noexcept {
  if (!transfer.attempted) return;
  auto& live = device._live;
  live.powerOnImage.reset();
  // A TMP116/N scratch write at 07 has no OFFSET or managed profile effect.
  if (command::accessFor(device._config.model, pointer) == command::Access::PROTECTED_WORD) return;
  const auto field = fieldFor(pointer);
  if (!field) return;
  if (!transfer.status.ok()) markDirty(DirtyReason::AMBIGUOUS_WRITE, *field);
  if (live.trust == ConfigTrust::DIRTY) live.affectedFields |= static_cast<std::uint8_t>(*field);
  if (pointer == command::config) {
    live.config.reset();
    live.shot = TMP11x::ShotState::UNKNOWN;
    device._alerts.thermHigh.reset();
    live.readyPending = false;
    if (transfer.status.ok()) {
      const auto mod = raw & command::modeMask;
      if (mod == command::modeMask) live.trigger = OwnedTrigger::CONFIRMED;
      else if (mod == 0x0400) live.trigger = OwnedTrigger::NONE;
    }
  } else if (pointer == command::offset) {
    live.offset.reset();
  } else {
    (pointer == command::lowLimit ? live.low : live.high).reset();
  }
}

}  // namespace TMP11x::detail
