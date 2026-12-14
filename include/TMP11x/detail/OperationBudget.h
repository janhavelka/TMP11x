#pragma once

#include <optional>

#include "TMP11x/Config.h"

namespace TMP11x::detail {

struct TransferResult;

// Shared by exclusive, timed register operations. Each clock sample is a
// floor reading in the binding's epoch, including the sample at callback return.
struct OperationBudget {
  static constexpr auto pending = Status::Error(Err::IN_PROGRESS, "Operation pending");
  static constexpr auto timeout = Status::Error(Err::OPERATION_TIMEOUT, "Operation deadline reached");
  static constexpr auto workLimit = Status::Error(Err::WORK_LIMIT, "Operation work allowance exhausted");

  std::uint32_t previousMs = 0;
  std::uint32_t remainingMs = 0;

  static Status validateTiming(const Config& binding) noexcept;

  void start(const Config& binding, std::uint32_t timeoutMs);

  Status finishTransfer(const TransferResult& transfer) noexcept;

  Status waitForUs(std::uint32_t durationUs, std::uint32_t elapsedMs = 0) noexcept;

  // OK grants one dispatch. Waiting checks consume no dispatch allowance.
  Status beforeDispatch(std::uint32_t now) noexcept;

  // Synchronous owners only. Honor a pending wait or establish a new minimum delay.
  Status awaitDispatch(const Config& binding, std::uint32_t delayUs = 0, std::uint32_t elapsedMs = 0);

  Status afterDispatch(Status status) const noexcept {
    return status.inProgress() && _dispatches == 256 ? workLimit : status;
  }

  // Advance elapsed time without charging a dispatch or a parked wait check.
  void advance(std::uint32_t now) noexcept;

  bool waiting() const noexcept { return _waitMs != 0; }

  // waitForUs admits only waits strictly inside the deadline. Advancing
  // the budget shortens the wait by the same amount as the elapsed time.
  std::optional<std::uint32_t> nextPollAtMs() const noexcept {
    if (!waiting()) return std::nullopt;
    return previousMs + _waitMs;
  }

 private:
  std::uint32_t _resolutionMs = 1;
  std::uint32_t _waitMs = 0;
  std::uint32_t _sameTickChecks = 0;
  unsigned _dispatches = 0;
};

}  // namespace TMP11x::detail
