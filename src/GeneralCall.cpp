#include "DeviceEvidence.h"
#include "OperationBudget.h"
#include "TMP11x/CommandTable.h"

namespace TMP11x {
namespace {

Status checkParticipants(TMP11x* const* list, std::size_t count) noexcept {
  if (!list || !count) return Status::Error(Err::INVALID_PARAM, "Missing segment participants");
  for (std::size_t i = 0; i < count; ++i) {
    const auto* device = list[i];
    if (!device) return Status::Error(Err::INVALID_PARAM, "Null segment participant");
    if (!device->isBound()) return Status::Error(Err::NOT_BOUND, "Unbound segment participant");
    if (device->operationActive() || device->resultPending()) {
      return Status::Error(Err::BUSY, "Operation or result owns a segment participant");
    }
  }
  return Status::Ok();
}

}  // namespace

GeneralCallResult generalCallReset(const Config& transport, TMP11x* const* participants, std::size_t count) {
  if (!transport.i2cGeneralCall) return {Status::Error(Err::UNSUPPORTED, "No general-call callback")};
  if (!detail::isValidInterval(transport.i2cTimeoutMs)) {
    return {Status::Error(Err::INVALID_CONFIG, "Invalid general-call timeout")};
  }
  const auto timing = detail::OperationBudget::validateTiming(transport);
  if (!timing.ok()) return {timing};
  detail::OperationBudget budget;
  budget.start(transport, transport.operationTimeoutMs);
  const auto admission = checkParticipants(participants, count);
  if (!admission.ok()) return {admission};
  for (std::size_t i = 0; i < count; ++i) {
    const auto eligible = detail::DeviceEvidence{*participants[i]}.admitGeneralCall();
    if (!eligible.ok()) return {eligible};
  }
  const auto grant = budget.beforeDispatch(transport.nowMs(transport.timeUser));
  if (!grant.ok()) return {grant};
  const auto transfer = detail::writeGeneralCallReset(transport, budget.remainingMs);
  if (transfer.attempted) {
    for (std::size_t i = 0; i < count; ++i) {
      detail::DeviceEvidence{*participants[i]}.invalidateForReset();
    }
  }
  return {budget.finishTransfer(transfer), transfer.status};
}

Status verifyGeneralCallIdle(TMP11x* const* aliases, std::size_t count) {
  const auto admission = checkParticipants(aliases, count);
  if (!admission.ok()) return admission;
  const auto transport = detail::RegisterTransport::tracked(*aliases[0]);
  const auto& binding = transport.binding;
  for (std::size_t i = 0; i < count; ++i) {
    const auto alias = aliases[i]->identityInfo();
    if (alias.i2cAddress != binding.i2cAddress || alias.model != binding.model) {
      return Status::Error(Err::INVALID_PARAM, "Expected aliases of one physical target");
    }
    if (alias.rawValid && !alias.compatible) {
      return Status::Error(Err::IDENTITY_MISMATCH, "Incompatible device ID", alias.raw);
    }
  }
  const auto timing = detail::OperationBudget::validateTiming(binding);
  if (!timing.ok()) return timing;
  detail::OperationBudget budget;
  budget.start(binding, binding.operationTimeoutMs);
  auto grant = budget.waitForUs(7000);
  while (grant.inProgress()) grant = budget.beforeDispatch(binding.nowMs(binding.timeUser));
  if (!grant.ok()) return grant;

  std::uint16_t raw = 0;
  auto transfer = detail::readWord(transport, command::eepromUnlock, raw, budget.remainingMs);
  const auto status = budget.finishTransfer(transfer);
  const bool busy = (raw & command::unlockBusy) != 0;
  for (std::size_t i = 0; i < count; ++i) {
    if (i != 0) transfer.completedMs.reset();  // Other aliases may use different clock epochs.
    detail::DeviceEvidence{*aliases[i]}.observeGeneralCallIdle(raw, transfer, status.ok());
  }
  if (!status.ok()) return status;
  if (busy) return Status::Error(Err::MEASUREMENT_NOT_READY, "EEPROM busy");
  return Status::Ok();
}

}  // namespace TMP11x
