#include "TMP11x/TMP11x.h"

#include "DeviceEvidence.h"
#include "Identity.h"
#include "ModelDescriptor.h"
#include "OperationBudget.h"

namespace TMP11x {

Status TMP11x::writeEepromScratch(std::uint8_t index, std::uint16_t value, TraceabilityLoss consent,
                                  ScratchResult& out) {
  out = {};
  if (jobOccupied()) return jobBusy;
  if (!isBound()) return Status::Error(Err::NOT_BOUND, "No sensor binding");
  if (consent != TraceabilityLoss::ACKNOWLEDGE) {
    return Status::Error(Err::INVALID_PARAM, "Acknowledge possible loss of traceability");
  }
  const auto& map = *detail::findModelDescriptor(_config.model);
  if (!index || index > map.capabilities.eepromWordCount) {
    return Status::Error(Err::INVALID_PARAM, "EEPROM index outside the selected model's range", index);
  }
  if (_eepromUnsafe || _sessionVeto != SessionVeto::NONE) {
    return Status::Error(Err::EEPROM_UNSAFE, "EEPROM unavailable for scratch");
  }
  if (!_config.i2cScratchWrite) return Status::Error(Err::UNSUPPORTED, "No scratch write callback");
  const auto timing = detail::OperationBudget::validateTiming(_config);
  if (!timing.ok()) return timing;

  detail::OperationBudget budget;
  budget.start(_config, _config.operationTimeoutMs);
  detail::DeviceEvidence evidence{*this};
  auto& original = out.original;
  original.identity.model = _config.model;
  original.identity.i2cAddress = _config.i2cAddress;
  original.failedPointer = command::deviceId;
  const auto id = evidence.identifyAfterReset(budget);
  if (id.transfer.status.ok()) {
    original.identity = _identity;
    original.identityAtMs = id.transfer.completedMs;
  }
  if (!id.status.ok()) return id.status;
  if (id.revisionChanged) return Status::Error(Err::INVALID_CONFIG, "Target revision changed");

  const auto captured = readEepromWords(original, &budget);
  if (!captured.ok()) return captured;

  // Only a new guard after the last original word can authorize this write.
  original.failedPointer = command::eepromUnlock;
  const auto grant = budget.awaitDispatch(_config);
  if (!grant.ok()) return grant;
  const auto guard = evidence.readGuard(budget, &original.lock);
  if (!guard.ok()) return guard;
  original.failedPointer.reset();

  const auto ready = budget.awaitDispatch(_config);
  if (!ready.ok()) return ready;
  const auto pointer = map.eepromPointers[index - 1];
  const auto write = detail::writeWord(detail::RegisterTransport::tracked(*this), pointer, value,
      {detail::WritePurpose::LOCKED_SCRATCH, _live.startupReady, true}, budget.remainingMs);
  if (write.completedMs) out.transferStatus = write.status;
  evidence.observeWrite(pointer, value, write);
  return budget.finishTransfer(write);
}

}  // namespace TMP11x
