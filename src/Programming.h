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

// One uninterrupted job through the last idle check. A returned plan grants no write access.
struct ProgramSteps {
  static Status admit(TMP11x& device, const ProgramRequest& request,
                      std::uint32_t timeoutMs, OperationToken& token);
  static bool allows(const RegisterTransport& transport, WriteAccess access,
                     std::uint8_t pointer, std::uint16_t value) noexcept;
  // On a fresh binding after MCU restart. Missing history leaves a physical veto.
  static Status restore(TMP11x& device, ProgramHistory evidence, const ProgramPlan& history) noexcept;
  static Status verifyIdle(TMP11x& device, TMP11x* const* aliases, std::size_t count);
  static Status verifyReload(TMP11x& device, ProgramReload reload, ProgramVerification& out);
  static void finish(TMP11x& device, Status status) noexcept;

 private:
  using Phase = TMP11x::ProgramState::Phase;
  static Status dispatch(TMP11x& device, std::uint32_t remainingMs);
};

}  // namespace TMP11x::detail
