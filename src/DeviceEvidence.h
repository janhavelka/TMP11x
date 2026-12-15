#pragma once

#include "RegisterTransport.h"

namespace TMP11x::detail {

struct OperationBudget;
struct IdentityResult;

// Record the physical outcome before the owner resolves its deadline or publishes output.
struct DeviceEvidence {
  TMP11x& device;

  // One tracked ID read. Synchronous owners can include the outstanding reset wait.
  IdentityResult identify(OperationBudget& budget);
  IdentityResult identifyAfterReset(OperationBudget& budget);
  // After a complete ID read, discard stale target evidence. Return true for a compatible revision change.
  bool observeIdentity(const IdentityInfo& previous) noexcept;
  void checkImageWord(std::uint8_t pointer, std::uint16_t raw) noexcept;
  // Record a complete EEPROM_UL word, including when its callback was late.
  Status observeGuard(std::uint16_t raw, std::optional<std::uint32_t> tick) noexcept;
  bool possiblyProgramming() const noexcept { return device._session && !device._session->awaitingReload; }
  bool sessionTargetBound() const noexcept;
  Status checkSessionTarget(TMP11x* const* list, std::size_t count) const noexcept;
  Status admitGeneralCall() const noexcept;
  void observeGeneralCallIdle(std::uint16_t raw, const TransferResult& transfer, bool timely) noexcept;
  void invalidateForReset() noexcept;
  AlertPinEffect alertPinEffect() const noexcept;
  void observeAlertResponse(const AlertResponse* response, AlertPinEffect route) noexcept;
  // One tracked guard read. Only callers that wait schedule a paced BUSY recheck.
  Status readGuard(OperationBudget& budget, std::optional<EepromLockObservation>* observation = nullptr);
  Status readTimedGuard(OperationBudget& budget, std::optional<EepromLockObservation>* observation = nullptr);
  // Consume one mapped shadow at the next index after the owner has established startup.
  Status readOriginal(EepromSnapshot& out, OperationBudget& budget);
  void observeProgramShutdown(std::uint16_t raw, const TransferResult& transfer) noexcept;

  // Compare owned registers, including managed OFFSET, and check unmanaged calibration continuity.
  Status observeRegister(std::uint8_t pointer, std::uint16_t raw, const TransferResult& transfer,
                         const SensorSettings* expected, ConfigReadSource source, bool timely = true) noexcept;
  void observeTemperature(const TransferResult& transfer) noexcept;
  void observeWrite(std::uint8_t pointer, std::uint16_t raw, const TransferResult& transfer) noexcept;

 private:
  void requireIdleCheck() noexcept;
  void observeBusy(std::optional<std::uint32_t> tick) noexcept;
  void loseReadiness() noexcept;
  void markDirty(DirtyReason reason, SettingsField field) noexcept;
  void captureConfig(std::uint16_t raw, std::optional<std::uint32_t> tick, ConfigReadSource source,
                     bool timely) noexcept;
};

}  // namespace TMP11x::detail
