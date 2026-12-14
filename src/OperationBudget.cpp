#include "OperationBudget.h"

namespace TMP11x::detail {

Status OperationBudget::validateTiming(const Config& binding) noexcept {
  if (!binding.nowMs) return Status::Error(Err::CLOCK_REQUIRED, "Operation requires a clock");
  if (!isValidInterval(binding.operationTimeoutMs) || !isValidInterval(binding.clockResolutionMs) ||
      binding.operationTimeoutMs < binding.clockResolutionMs) {
    return Status::Error(Err::INVALID_CONFIG, "Operation budget must cover at least one clock tick");
  }
  return Status::Ok();
}

void OperationBudget::start(const Config& binding, std::uint32_t timeoutMs) {
  _resolutionMs = binding.clockResolutionMs;
  remainingMs = (timeoutMs / _resolutionMs) * _resolutionMs;
  previousMs = binding.nowMs(binding.timeUser);
}

Status OperationBudget::finishTransfer(const TransferResult& transfer) noexcept {
  if (transfer.completedMs) advance(*transfer.completedMs);
  return remainingMs == 0 ? timeout : transfer.status;
}

Status OperationBudget::waitForUs(std::uint32_t durationUs, std::uint32_t elapsedMs) noexcept {
  const std::uint64_t tickUs = static_cast<std::uint64_t>(_resolutionMs) * 1000;
  // One extra tick covers the unknown phase of the originating callback.
  const auto delay = (1 + (durationUs + tickUs - 1) / tickUs) * _resolutionMs;
  const auto outstanding = elapsedMs < delay ? delay - elapsedMs : 0;
  if (outstanding >= remainingMs) return timeout;
  _waitMs = static_cast<std::uint32_t>(outstanding);
  return pending;
}

Status OperationBudget::beforeDispatch(std::uint32_t now) noexcept {
  const bool sameTick = now == previousMs;
  advance(now);
  if (remainingMs == 0) return timeout;
  if (_waitMs != 0) {
    if (sameTick && ++_sameTickChecks > 1000000u) return workLimit;
    return pending;
  }
  _sameTickChecks = 0;
  ++_dispatches;
  return Status::Ok();
}

Status OperationBudget::awaitDispatch(const Config& binding, std::uint32_t delayUs, std::uint32_t elapsedMs) {
  auto status = afterDispatch(delayUs ? waitForUs(delayUs, elapsedMs) : pending);
  while (status.inProgress()) status = beforeDispatch(binding.nowMs(binding.timeUser));
  return status;
}

void OperationBudget::advance(std::uint32_t now) noexcept {
  const std::uint32_t elapsed = now - previousMs;
  previousMs = now;
  remainingMs = elapsed < remainingMs ? remainingMs - elapsed : 0;
  _waitMs = elapsed < _waitMs ? _waitMs - elapsed : 0;
  if (elapsed != 0) _sameTickChecks = 0;
}

}  // namespace TMP11x::detail
