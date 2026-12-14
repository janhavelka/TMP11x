#pragma once

#include "OperationBudget.h"

namespace TMP11x::detail {

// Data slots follow the one-based shadow map. Disengaged entries are never selected.
struct ProgramRequest {
  SensorSettings settings{};
  std::uint8_t fields = 0;
  std::array<std::optional<std::uint16_t>, 4> data{};
  TraceabilityLoss consent = TraceabilityLoss::REFUSE;
};

// The comparison API and the commissioning job use the same encodings and masks.
Status selectDefaults(Model model, const SensorSettings& settings, std::uint8_t fields, ProgramPlan& plan) noexcept;
std::uint16_t matchingWords(Model model, const ProgramPlan& plan,
                            const std::array<std::uint16_t, 16>& image) noexcept;
std::uint8_t matchingSettings(std::uint16_t pointers) noexcept;

// Internal locked preparation only. A successful preflight is never permission
// for a later job to unlock. The owner must retain the slot through any write.
struct ProgramSteps {
  static Status admitPreflight(TMP11x& device, const ProgramRequest& request,
                               std::uint32_t timeoutMs, OperationToken& token);

 private:
  using Phase = TMP11x::ProgramState::Phase;
  static Status dispatch(TMP11x& device, std::uint32_t remainingMs);
};

}  // namespace TMP11x::detail
