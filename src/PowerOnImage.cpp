#include "TMP11x/TMP11x.h"

#include "DeviceEvidence.h"
#include "Identity.h"
#include "ModelDescriptor.h"
#include "OperationBudget.h"
#include "Programming.h"

namespace TMP11x {

Status TMP11x::readPowerOnImage(ReloadEvidence reload, RegisterSnapshot& out) {
  out = {};
  if (jobOccupied()) return jobBusy;
  if (!isBound()) return Status::Error(Err::NOT_BOUND, "No sensor binding");
  if (_live.initialized || _live.trust != ConfigTrust::UNKNOWN) {
    return Status::Error(Err::INVALID_CONFIG, "Capture before initialization");
  }
  if (reload != ReloadEvidence::SAME_TARGET_UNCHANGED) {
    return Status::Error(Err::INVALID_PARAM, "Unchanged target after witnessed reload required");
  }
  if (_eepromUnsafe) return Status::Error(Err::EEPROM_UNSAFE, "Observed unlocked EEPROM");
  const auto timing = detail::OperationBudget::validateTiming(_config);
  if (!timing.ok()) return timing;

  _live.powerOnImage.reset();
  detail::OperationBudget budget;
  budget.start(_config, _config.operationTimeoutMs);
  detail::DeviceEvidence evidence{*this};
  out.identity.model = _config.model;
  out.identity.i2cAddress = _config.i2cAddress;
  out.failedPointer = command::deviceId;
  const auto id = evidence.identifyAfterReset(budget);
  if (id.transfer.status.ok()) {
    out.identity = _identity;
    out.words[out.wordCount++] = {_identity, command::deviceId, _identity.raw, id.transfer.completedMs,
                                  0, _live.trust, _live.startupReady, _live.profileGeneration};
  }
  const auto identity = id.sameTargetStatus();
  if (!identity.ok()) return identity;

  // Each pointer gets exactly one read. A BUSY response ends this capture.
  constexpr std::uint8_t pointers[] = {command::eepromUnlock, command::config, command::highLimit,
      command::lowLimit, command::eeprom1, command::eeprom2, command::offset, command::lastEeprom};
  for (const auto pointer : pointers) {
    out.failedPointer = pointer;
    const auto grant = budget.awaitDispatch(_config, _live.startupReady ? 0 : detail::startupWaitUs);
    if (!grant.ok()) return grant;
    _live.startupReady = true;
    std::uint16_t raw = 0;
    const auto transfer = detail::readWord(detail::RegisterTransport::tracked(*this), pointer, raw, budget.remainingMs);
    const auto status = budget.finishTransfer(transfer);
    Status observed{};
    std::uint16_t clearMask = 0;
    if (pointer == command::eepromUnlock) {
      if (transfer.status.ok()) observed = evidence.observeGuard(raw, transfer.completedMs);
    } else if (command::accessFor(_config.model, pointer) != command::Access::PROTECTED_WORD) {
      observed = evidence.observeRegister(pointer, raw, transfer, nullptr, ConfigReadSource::POWER_ON_IMAGE, status.ok());
      if (pointer == command::config && transfer.status.ok()) {
        clearMask = _live.config->readClearMask;
        if (raw & command::configBusy) {
          observed = Status::Error(Err::MEASUREMENT_NOT_READY, "EEPROM busy");
        } else if (_live.config->mode == ObservedMode::ONE_SHOT) {
          observed = Status::Error(Err::INVALID_CONFIG, "One-shot mode contradicts unchanged power-on image");
        }
      }
    }
    if (transfer.status.ok()) {
      out.words[out.wordCount++] = {_identity, pointer, raw, transfer.completedMs, clearMask,
                                    _live.trust, _live.startupReady, _live.profileGeneration};
    } else if (pointer == command::config && transfer.attempted) {
      out.possibleReadClearMask = command::dataReady | command::highFlag | command::lowFlag;
    }
    if (!status.ok()) return status;
    if (!observed.ok()) return observed;
  }

  auto& image = _live.powerOnImage.emplace();
  for (std::size_t i = 0; i < out.wordCount; ++i) image[out.words[i].pointer] = out.words[i].raw;
  out.failedPointer.reset();
  return Status::Ok();
}

Status TMP11x::comparePowerOnDefaults(const SensorSettings& settings, std::uint8_t fields,
                                      std::uint8_t& matchingFields) const noexcept {
  matchingFields = 0;
  if (jobOccupied()) return jobBusy;
  if (!isBound()) return Status::Error(Err::NOT_BOUND, "No sensor binding");
  ProgramPlan plan;
  const auto status = detail::selectDefaults(_config.model, settings, fields, plan);
  if (!status.ok()) return status;
  if (!_live.powerOnImage) return Status::Error(Err::RESULT_NOT_AVAILABLE, "No qualified power-on image");
  matchingFields = detail::matchingSettings(detail::matchingWords(_config.model, plan, *_live.powerOnImage));
  return Status::Ok();
}

}  // namespace TMP11x
