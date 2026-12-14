#include "Reset.h"

#include "DeviceEvidence.h"
#include "Identity.h"
#include "ModelDescriptor.h"

namespace TMP11x::detail {

Status Reset::readGuard(std::uint32_t delayUs) {
  auto admission = _budget.awaitDispatch(_device._config, delayUs);
  while (admission.ok()) {
    // Either verified startup proof exists or the FIRST_ACK wait has elapsed.
    _device._live.startupReady = true;
    const auto guard = DeviceEvidence{_device}.readTimedGuard(_budget);
    if (!guard.inProgress()) return guard;
    admission = _budget.awaitDispatch(_device._config);
  }
  return admission;
}

Status Reset::identifyAndGuard() {
  const auto id = DeviceEvidence{_device}.identifyAfterReset(_budget);
  if (!id.status.ok()) return id.status;
  return readGuard(startupWaitUs);
}

Status Reset::readCommandInput(std::uint16_t& stableWord) {
  for (;;) {
    const auto admission = _budget.awaitDispatch(_device._config);
    if (!admission.ok()) return admission;
    std::uint16_t raw = 0;
    const auto transfer = readWord(RegisterTransport::tracked(_device), command::config, raw, _budget.remainingMs);
    const auto status = _budget.finishTransfer(transfer);
    DeviceEvidence{_device}.observeRegister(command::config, raw, transfer, nullptr,
                                            ConfigReadSource::RESET_PREFLIGHT, status.ok());
    if (!status.ok()) return status;
    if (!(raw & command::configBusy)) {
      stableWord = raw & command::stableConfigMask;
      return Status::Ok();
    }
    const auto guard = readGuard(1000);
    if (!guard.ok()) return guard;
  }
}

Status Reset::issueCommand(Source source) {
  const auto& binding = _device._config;
  if (!_device.isBound()) return Status::Error(Err::NOT_BOUND, "No sensor binding");
  if (!findModelDescriptor(binding.model)->capabilities.hasAddressedReset) {
    return Status::Error(Err::UNSUPPORTED, "Model has no addressed reset");
  }
  const auto& live = _device._live;
  if (source == Source::OBSERVED) {
    if (live.unresolvedDirtyReason() != DirtyReason::NONE) {
      return Status::Error(Err::CONFIG_DIRTY, "Recover the dirty profile before reset");
    }
    if (live.initialized || live.trust != ConfigTrust::UNKNOWN) {
      return Status::Error(Err::INVALID_CONFIG, "Use reset for an initialized profile");
    }
  } else {
    if (!live.initialized || !live.startupReady) {
      return Status::Error(Err::NOT_INITIALIZED, "Reset requires initialized startup proof");
    }
    if (live.trust != ConfigTrust::VERIFIED) return Status::Error(Err::CONFIG_DIRTY, "Verified profile required");
  }
  if (_device._eepromUnsafe) return Status::Error(Err::EEPROM_UNSAFE, "Observed unlocked EEPROM");
  const auto timing = OperationBudget::validateTiming(binding);
  if (!timing.ok()) return timing;
  std::uint16_t stableWord = 0;
  if (source == Source::VERIFIED) {
    const auto encoding = encodeConfiguration(binding.model, binding.settings, stableWord);
    if (!encoding.ok()) return encoding;
  }

  _device._live.shot = TMP11x::ShotState::UNKNOWN;
  _budget.start(binding, binding.operationTimeoutMs);
  const auto guard = source == Source::OBSERVED ? identifyAndGuard() : readGuard();
  if (!guard.ok()) return guard;
  if (source == Source::OBSERVED) {
    const auto input = readCommandInput(stableWord);
    if (!input.ok()) return input;
  }

  const auto admission = _budget.awaitDispatch(binding);
  if (!admission.ok()) return admission;
  const WriteAccess access{WritePurpose::ADDRESSED_RESET, live.startupReady, guard.ok()};
  // The callback may apply the command even if it reports an error.
  DeviceEvidence{_device}.invalidateForReset();
  const auto result = writeWord(RegisterTransport::tracked(_device), command::config,
                                stableWord | command::softReset, access, _budget.remainingMs);
  if (result.attempted) _device._pendingReset = TMP11x::PendingReset{binding.i2cAddress, result.completedMs};
  return _budget.finishTransfer(result);
}

Status Reset::readProfile() {
  const auto transport = RegisterTransport::tracked(_device);
  Status firstMismatch{};
  // Every model admitted for addressed reset also has OFFSET.
  for (const auto pointer : {command::config, command::lowLimit, command::highLimit, command::offset}) {
    for (;;) {
      const auto admission = _budget.awaitDispatch(_device._config);
      if (!admission.ok()) return admission;
      std::uint16_t raw = 0;
      const auto transfer = readWord(transport, pointer, raw, _budget.remainingMs);
      const auto status = _budget.finishTransfer(transfer);
      const auto match = DeviceEvidence{_device}.observeRegister(
          pointer, raw, transfer, &transport.binding.settings, ConfigReadSource::RESET, status.ok());
      if (!status.ok()) return status;
      if (firstMismatch.ok() && !match.ok()) firstMismatch = match;
      if (pointer != command::config || !(raw & command::configBusy)) break;
      // CONFIG acknowledged flags, but BUSY invalidated the preceding guard.
      const auto guard = readGuard(1000);
      if (!guard.ok()) return guard;
    }
  }
  return firstMismatch;
}

Status Reset::run(Source source) {
  const auto issued = issueCommand(source);
  if (!issued.ok() || source == Source::OBSERVED) return issued;
  const auto guard = identifyAndGuard();
  if (!guard.ok()) return guard;
  return readProfile();
}

}  // namespace TMP11x::detail
