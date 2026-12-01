#pragma once

#include "OperationBudget.h"

namespace TMP11x::detail {

// Blocking calls and the cooperative slot each own one state and one budget.
struct AcquisitionSteps {
  TMP11x& device;
  TMP11x::AcquisitionState& state;
  OperationBudget& budget;
  ReadKind kind;
  bool timed;

  static Status validateProfile(const TMP11x& device, ReadKind kind);
  static void discardClaimedReady(TMP11x& device, const TMP11x::AcquisitionState& state, ReadKind kind) noexcept;
  Status prepare();
  Status dispatch(Sample& out);
  static Status dispatchJob(TMP11x& device, std::uint32_t remainingMs);

 private:
  using Phase = TMP11x::AcquisitionState::Phase;
  Status readGuard();
  Status readConfig();
  Status writeConfig();
  Status preparePoll();
  Status renewGuard();
  Status finish(const TransferResult& result) noexcept;
};

// One owner-serialized acquisition. Admission is bus-silent. Each step
// parks, performs local work or invokes at most one terminal bus callback.
// Dropping a pending operation performs no I/O and leaves physical evidence intact.
struct Acquisition {
  Acquisition(TMP11x& device, ReadKind kind) noexcept : _device(device), _kind(kind) {}
  Acquisition(const Acquisition&) = delete;
  Acquisition& operator=(const Acquisition&) = delete;

  Status start(std::optional<std::uint32_t> timeoutMs);
  Status step(Sample& out);
  Status run(Sample& out, std::optional<std::uint32_t> timeoutMs = std::nullopt);

 private:
  Status admit(std::optional<std::uint32_t> timeoutMs);

  TMP11x& _device;
  ReadKind _kind;
  TMP11x::AcquisitionState _state{};
  Status _status = Status::Error(Err::INVALID_PARAM, "Acquisition has not started");
  OperationBudget _budget;
  bool _started = false;
  bool _timed = false;
};

}  // namespace TMP11x::detail
