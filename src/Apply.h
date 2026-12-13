#pragma once

#include "OperationBudget.h"

namespace TMP11x::detail {

// Both callers drive these phases with their own persistent state and deadline.
struct ApplySteps {
  TMP11x& device;
  TMP11x::ApplyState& state;
  const SensorSettings& candidate;
  OperationBudget& budget;
  AdoptionEvidence* adoption = nullptr;

  void prepare(bool replayingTarget);
  Status dispatch();
  void finish(Status status) noexcept;

  static Status admitJob(TMP11x& device, OperationKind kind, const Config& config,
                         std::uint32_t timeoutMs, OperationToken& token,
                         ReloadEvidence reload = ReloadEvidence::UNKNOWN);
  static ApplySteps forJob(TMP11x& device) noexcept;
  static Status dispatchJob(TMP11x& device, std::uint32_t remainingMs);

 private:
  using Phase = TMP11x::ApplyState::Phase;
  Status readIdentityStep();
  Status readGuard();
  Status readAdoptionWord(std::uint8_t pointer);
  Status readConfig();
  Status readLimit(std::uint8_t pointer);
  Status readOffset();
  Phase beforeBaseline() const noexcept;
  Status writeConfig(const SensorSettings& settings, Phase next);
  void commitTarget() const;
  Status writeSettingWord(std::uint8_t pointer, Phase next);
};

// Blocking driver for the same single-callback phases used by owner polling.
struct Apply {
  explicit Apply(TMP11x& device) noexcept : Apply(device, device._config.settings) {
    _replayingTarget = true;
  }
  Apply(TMP11x& device, const SensorSettings& candidate) noexcept
      : _device(device), _candidate(candidate) {}
  Apply(TMP11x& device, const SensorSettings& candidate, AdoptionEvidence& evidence, ReloadEvidence reload) noexcept
      : _device(device), _candidate(candidate), _adoption(&evidence) {
    _state.reload = reload;
  }
  Apply(const Apply&) = delete;
  Apply& operator=(const Apply&) = delete;

  Status start();
  Status step();
  Status run();

  const auto& alerts() const noexcept { return _device._alerts; }
  std::optional<std::uint32_t> baselineMs() const noexcept { return _device._live.baselineMs; }
  bool readyPending() const noexcept { return _device._live.readyPending; }
  bool readyHistoryUncertain() const noexcept { return _device._live.readyHistoryUncertain; }

 private:
  TMP11x& _device;
  SensorSettings _candidate;
  AdoptionEvidence* _adoption = nullptr;
  TMP11x::ApplyState _state{};
  OperationBudget _budget;
  Status _status = Status::Error(Err::INVALID_PARAM, "Apply has not started");
  bool _started = false;
  bool _replayingTarget = false;
};

}  // namespace TMP11x::detail
