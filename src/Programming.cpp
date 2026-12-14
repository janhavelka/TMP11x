#include "Programming.h"

#include "DeviceEvidence.h"
#include "Identity.h"
#include "ModelDescriptor.h"
#include "Operations.h"

namespace TMP11x::detail {
namespace {

constexpr auto pending = OperationBudget::pending;

constexpr std::uint16_t bit(std::uint8_t pointer) noexcept {
  return static_cast<std::uint16_t>(1u << pointer);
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

Status ProgramSteps::admitPreflight(TMP11x& device, const ProgramRequest& request,
                                    std::uint32_t timeoutMs, OperationToken& token) {
  if (device.jobOccupied()) return TMP11x::jobBusy;
  if (!device.isBound()) return Status::Error(Err::NOT_BOUND, "No sensor binding");
  if (device._sessionVeto != TMP11x::SessionVeto::NONE) {
    return Status::Error(Err::EEPROM_UNSAFE, "Unresolved programming session");
  }
  const auto& binding = device._config;
  ProgramPlan plan;
  const auto selected = makePlan(binding.model, request, plan);
  if (!selected.ok()) return selected;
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

Status ProgramSteps::dispatch(TMP11x& device, std::uint32_t remainingMs) {
  auto& job = device._job;
  auto& phase = job.program.phase;
  auto& plan = *job.result.program;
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
      if (!id.status.ok()) return id.status;
      if (id.revisionChanged) return Status::Error(Err::INVALID_CONFIG, "Target revision changed");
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
      if (!guard.ok()) return guard;
      if (phase == Phase::FINAL_GUARD) return Status::Ok();
      phase = Phase::VERIFY;
      return pending;
    }
  }
  return Status::Error(Err::INVALID_CONFIG, "Unexpected commissioning phase");
}

}  // namespace TMP11x::detail
